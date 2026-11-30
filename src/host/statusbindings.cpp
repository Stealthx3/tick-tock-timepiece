// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statusbindings.h"
#include "statussources.h"

#include <KConfigGroup>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcStatus, "ticktock.timepiece.status")

namespace
{
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;

const QString nightLightService = u"org.kde.KWin.NightLight"_s;
const QString nightLightPath = u"/org/kde/KWin/NightLight"_s;

const QString powerDevilService = u"org.kde.Solid.PowerManagement"_s;
const QString profilePath = u"/org/kde/Solid/PowerManagement/Actions/PowerProfile"_s;
const QString profileInterface = u"org.kde.Solid.PowerManagement.Actions.PowerProfile"_s;

const QString upowerService = u"org.freedesktop.UPower"_s;
const QString displayDevicePath = u"/org/freedesktop/UPower/devices/DisplayDevice"_s;
const QString deviceInterface = u"org.freedesktop.UPower.Device"_s;
} // namespace

// ---- SwitchBinding ----------------------------------------------------------

SwitchBinding::SwitchBinding(const QString &id, const QString &label, QObject *parent)
    : QObject(parent)
    , m_id(id)
    , m_label(label)
{
}

void SwitchBinding::request(double v)
{
    requestSwitch(v > 0.5);
}

void SwitchBinding::requestSwitch(bool on)
{
    if (!m_available) {
        return;
    }
    qCInfo(lcStatus) << m_id << "switch" << on;
    switchSource(on);
}

void SwitchBinding::setState(bool available, bool on)
{
    if (available == m_available && on == m_on) {
        return;
    }
    m_available = available;
    m_on = on;
    Q_EMIT changed();
}

// ---- Do not disturb ---------------------------------------------------------

DoNotDisturbBinding::DoNotDisturbBinding(QObject *parent)
    : SwitchBinding(u"do-not-disturb"_s, u"Do not disturb"_s, parent)
    , m_config(KSharedConfig::openConfig(u"tick-tock-notificationsrc"_s))
{
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this] {
        read();
    });
    read();
}

void DoNotDisturbBinding::read()
{
    m_config->reparseConfiguration();
    setState(true, m_config->group(u"General"_s).readEntry("DoNotDisturb", false));
}

void DoNotDisturbBinding::switchSource(bool on)
{
    // KConfig::Notify tells tick-tock-notifications (and other watchers) at once.
    m_config->group(u"General"_s).writeEntry("DoNotDisturb", on, KConfig::Notify);
    m_config->sync();
    setState(true, on);
}

// ---- Night light ------------------------------------------------------------

NightLightBinding::NightLightBinding(QObject *parent)
    : SwitchBinding(u"night-light"_s, u"Night light"_s, parent)
{
    QDBusConnection::sessionBus().connect(nightLightService, nightLightPath, propertiesInterface, u"PropertiesChanged"_s, this,
                                          SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    read();
}

void NightLightBinding::read()
{
    QDBusMessage get = QDBusMessage::createMethodCall(nightLightService, nightLightPath, propertiesInterface, u"GetAll"_s);
    get << nightLightService;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *call;
        if (reply.isError()) {
            qCInfo(lcStatus) << "night light: KWin's NightLight is not on the bus:" << reply.error().message();
            setState(false, false);
            return;
        }
        onPropertiesChanged(nightLightService, reply.value(), {});
    });
}

void NightLightBinding::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    if (interface != nightLightService) {
        return;
    }
    if (changed.contains(u"enabled"_s)) {
        m_enabled = changed.value(u"enabled"_s).toBool();
    }
    if (changed.contains(u"inhibited"_s)) {
        m_inhibited = changed.value(u"inhibited"_s).toBool();
    }
    const bool available = changed.contains(u"available"_s) ? changed.value(u"available"_s).toBool() : true;
    setState(available, m_enabled && !m_inhibited);
}

void NightLightBinding::switchSource(bool on)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!on && !m_holding) {
        QDBusMessage call = QDBusMessage::createMethodCall(nightLightService, nightLightPath, nightLightService, u"inhibit"_s);
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        m_holding = true;
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            QDBusPendingReply<uint> reply = *c;
            if (reply.isError()) {
                m_holding = false;
                qCWarning(lcStatus) << "night light: inhibit failed:" << reply.error().message();
                return;
            }
            m_cookie = reply.value();
            read();
        });
    } else if (on && m_holding) {
        QDBusMessage call = QDBusMessage::createMethodCall(nightLightService, nightLightPath, nightLightService, u"uninhibit"_s);
        call << m_cookie;
        m_holding = false;
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            read();
        });
    } else if (on) {
        // Inhibited by someone else, or off in System Settings: not ours to change.
        qCInfo(lcStatus) << "night light: nothing to lift (enabled" << m_enabled << "inhibited" << m_inhibited << ")";
        read();
    }
}

// ---- Wi-Fi and Bluetooth ----------------------------------------------------

WifiBinding::WifiBinding(NetworkStatus *network, QObject *parent)
    : SwitchBinding(u"wifi"_s, u"Wi-Fi"_s, parent)
    , m_network(network)
{
    const auto follow = [this] {
        setState(m_network->available() && m_network->hasWifi(), m_network->wifiEnabled());
    };
    connect(m_network, &NetworkStatus::changed, this, follow);
    follow();
}

void WifiBinding::switchSource(bool on)
{
    m_network->setWifiEnabled(on);
}

BluetoothBinding::BluetoothBinding(BluetoothStatus *bluetooth, QObject *parent)
    : SwitchBinding(u"bluetooth"_s, u"Bluetooth"_s, parent)
    , m_bluetooth(bluetooth)
{
    const auto follow = [this] {
        setState(m_bluetooth->available(), m_bluetooth->powered());
    };
    connect(m_bluetooth, &BluetoothStatus::changed, this, follow);
    follow();
}

void BluetoothBinding::switchSource(bool on)
{
    m_bluetooth->setPowered(on);
}

// ---- Power profiles and the battery -----------------------------------------

PowerStatus::PowerStatus(QObject *parent)
    : QObject(parent)
{
    QDBusConnection session = QDBusConnection::sessionBus();
    session.connect(powerDevilService, profilePath, profileInterface, u"currentProfileChanged"_s, this, SLOT(onProfile(QString)));
    session.connect(powerDevilService, profilePath, profileInterface, u"profileChoicesChanged"_s, this, SLOT(onProfileChoices(QStringList)));
    readProfiles();

    QDBusConnection::systemBus().connect(upowerService, displayDevicePath, propertiesInterface, u"PropertiesChanged"_s, this, SLOT(readBattery()));
    readBattery();
}

void PowerStatus::readProfiles()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const auto ask = [this, &bus](const QString &method, auto handle) {
        QDBusMessage call = QDBusMessage::createMethodCall(powerDevilService, profilePath, profileInterface, method);
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [handle](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            const QDBusMessage reply = c->reply();
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                handle(reply.arguments().first());
            }
        });
    };
    ask(u"profileChoices"_s, [this](const QVariant &v) {
        onProfileChoices(v.toStringList());
    });
    ask(u"currentProfile"_s, [this](const QVariant &v) {
        onProfile(v.toString());
    });
}

void PowerStatus::onProfile(const QString &profile)
{
    if (profile != m_active) {
        m_active = profile;
        Q_EMIT changed();
    }
}

void PowerStatus::onProfileChoices(const QStringList &choices)
{
    if (choices != m_profiles) {
        m_profiles = choices;
        Q_EMIT changed();
    }
}

void PowerStatus::setProfile(const QString &profile)
{
    if (!m_profiles.contains(profile)) {
        return;
    }
    qCInfo(lcStatus) << "power profile" << profile;
    QDBusMessage call = QDBusMessage::createMethodCall(powerDevilService, profilePath, profileInterface, u"setProfile"_s);
    call << profile;
    QDBusConnection::sessionBus().asyncCall(call);
}

void PowerStatus::readBattery()
{
    QDBusMessage get = QDBusMessage::createMethodCall(upowerService, displayDevicePath, propertiesInterface, u"GetAll"_s);
    get << deviceInterface;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *call;
        int percentage = -1;
        bool charging = false;
        bool low = false;
        if (!reply.isError()) {
            const QVariantMap p = reply.value();
            if (p.value(u"IsPresent"_s).toBool()) {
                percentage = qRound(p.value(u"Percentage"_s).toDouble());
                const uint state = p.value(u"State"_s).toUInt();
                charging = state == 1 || state == 4; // charging, fully charged
                low = p.value(u"WarningLevel"_s).toUInt() >= 3; // low, critical, action
            }
        }
        if (percentage != m_percentage || charging != m_charging || low != m_low) {
            m_percentage = percentage;
            m_charging = charging;
            m_low = low;
            Q_EMIT changed();
        }
    });
}
