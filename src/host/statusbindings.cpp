// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statusbindings.h"
#include "statussources.h"

#include <KConfigGroup>
#include <QDBusConnection>
#include <QStandardPaths>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcStatus, "ticktock.timepiece.status")

namespace
{
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;

const QString notificationsService = u"org.ticktock.Notifications"_s;
const QString notificationsPath = u"/Notifications"_s;
const QString notificationsInterface = u"org.ticktock.Notifications"_s;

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

DoNotDisturbBinding::DoNotDisturbBinding(QObject *parent, const QDBusConnection &bus)
    : SwitchBinding(u"do-not-disturb"_s, u"Do not disturb"_s, parent)
    , m_bus(bus)
{
    auto *w = new QDBusServiceWatcher(notificationsService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        read();
    });
    m_bus.connect(notificationsService, notificationsPath, notificationsInterface, u"DoNotDisturbChanged"_s, this, SLOT(onChanged(bool)));
    read();
}

void DoNotDisturbBinding::read()
{
    const int generation = ++m_generation;
    QDBusMessage get = QDBusMessage::createMethodCall(notificationsService, notificationsPath, propertiesInterface, u"Get"_s);
    get << notificationsInterface << u"DoNotDisturb"_s;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(get, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (generation != m_generation) {
            return; // a newer read is on its way
        }
        const QDBusPendingReply<QDBusVariant> reply = *c;
        if (reply.isError()) {
            setState(false, false); // not running: the flip is dimmed
            return;
        }
        setState(true, reply.value().variant().toBool());
    });
}

void DoNotDisturbBinding::onChanged(bool on)
{
    ++m_generation; // the signal is newer than any read on its way
    setState(true, on);
}

void DoNotDisturbBinding::switchSource(bool on)
{
    // The state follows DoNotDisturbChanged, sent once it really changed.
    QDBusMessage set = QDBusMessage::createMethodCall(notificationsService, notificationsPath, notificationsInterface, u"SetDoNotDisturb"_s);
    set << on;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(set, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, on](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (c->isError()) {
            qCWarning(lcStatus) << "do-not-disturb: cannot switch" << (on ? "on:" : "off:") << c->error().message();
            read();
        }
    });
}

// ---- Night light ------------------------------------------------------------

NightLightSwitch::NightLightSwitch(QObject *parent)
    : SwitchBinding(u"night-light-on"_s, u"Night light"_s, parent)
{
    QDBusConnection::sessionBus().connect(nightLightService, nightLightPath, propertiesInterface, u"PropertiesChanged"_s, this,
                                          SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    // KWin restarting drops our inhibition and the cached state: forget both
    // and read again.
    auto *watcher = new QDBusServiceWatcher(nightLightService, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_holding = false;
        m_cancelPending = false;
        read();
    });
    read();
}

void NightLightSwitch::read()
{
    QDBusMessage get = QDBusMessage::createMethodCall(nightLightService, nightLightPath, propertiesInterface, u"GetAll"_s);
    get << nightLightService;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *call;
        if (reply.isError()) {
            qCInfo(lcStatus) << "night light: KWin's NightLight is not on the bus:" << reply.error().message();
            m_nlAvailable = false;
            setState(false, false);
            return;
        }
        onPropertiesChanged(nightLightService, reply.value(), {});
    });
}

void NightLightSwitch::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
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
    if (changed.contains(u"available"_s)) {
        m_nlAvailable = changed.value(u"available"_s).toBool();
    }
    setState(m_nlAvailable, m_enabled && !m_inhibited);
}

void NightLightSwitch::uninhibit(uint cookie)
{
    QDBusMessage call = QDBusMessage::createMethodCall(nightLightService, nightLightPath, nightLightService, u"uninhibit"_s);
    call << cookie;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        read();
    });
}

void NightLightSwitch::switchSource(bool on)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!on && m_inhibitPending) {
        m_cancelPending = false; // off again before the reply: keep the hold
    } else if (!on && !m_holding) {
        QDBusMessage call = QDBusMessage::createMethodCall(nightLightService, nightLightPath, nightLightService, u"inhibit"_s);
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        m_inhibitPending = true;
        m_cancelPending = false;
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            m_inhibitPending = false;
            QDBusPendingReply<uint> reply = *c;
            if (reply.isError()) {
                m_cancelPending = false;
                qCWarning(lcStatus) << "night light: inhibit failed:" << reply.error().message();
                return;
            }
            if (m_cancelPending) {
                // Switched back on while the reply was on its way: lift it at once.
                m_cancelPending = false;
                uninhibit(reply.value());
                return;
            }
            m_holding = true;
            m_cookie = reply.value();
            read();
        });
    } else if (on && m_inhibitPending) {
        m_cancelPending = true; // lifted when the reply brings the cookie
    } else if (on && m_holding) {
        m_holding = false;
        uninhibit(m_cookie);
    } else if (on) {
        // Inhibited by someone else, or off in System Settings: not ours to change.
        qCInfo(lcStatus) << "night light: nothing to lift (enabled" << m_enabled << "inhibited" << m_inhibited << ")";
        read();
    }
}

// ---- Mute -------------------------------------------------------------------
// Through properties and invokables, so this builds without WirePlumber.

MuteBinding::MuteBinding(const QString &id, QObject *audio, bool input, QObject *parent)
    : SwitchBinding(id, input ? u"Mute microphone"_s : u"Mute"_s, parent)
    , m_audio(audio)
    , m_input(input)
{
    connect(m_audio, SIGNAL(changed()), this, SLOT(follow()));
    follow();
}

void MuteBinding::follow()
{
    // Only with a default device whose mute can be read (an output or input
    // WirePlumber names may not be readable for a moment, or longer: the
    // fault of 2026-12-20).
    const bool available = m_audio->property("available").toBool() && m_audio->property(m_input ? "hasInput" : "hasOutput").toBool();
    setState(available, m_audio->property(m_input ? "inputMuted" : "outputMuted").toBool());
}

void MuteBinding::switchSource(bool on)
{
    QMetaObject::invokeMethod(m_audio, m_input ? "setInputMuted" : "setOutputMuted", Q_ARG(bool, on));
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

AirplaneBinding::AirplaneBinding(NetworkStatus *network, BluetoothStatus *bluetooth, QObject *parent)
    : SwitchBinding(u"airplane-mode"_s, u"Airplane mode"_s, parent)
    , m_network(network)
    , m_bluetooth(bluetooth)
    , m_config(KSharedConfig::openConfig(u"plasma-nm"_s))
{
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == u"General"_s) {
            follow();
        }
    });
    connect(m_network, &NetworkStatus::changed, this, &AirplaneBinding::follow);
    follow();
}

void AirplaneBinding::follow()
{
    m_config->reparseConfiguration();
    setState(m_network->available(), KConfigGroup(m_config, u"General"_s).readEntry("AirplaneModeEnabled", false));
}

void AirplaneBinding::switchSource(bool on)
{
    qCInfo(lcStatus) << "airplane mode" << on;
    if (on) {
        m_wifiWas = m_network->wifiEnabled();
        m_wwanWas = m_network->wwanEnabled();
        m_bluetoothWas = m_bluetooth && m_bluetooth->available() && m_bluetooth->powered();
        m_remembered = true;
        if (m_bluetooth) {
            m_bluetooth->setPowered(false);
        }
        m_network->setWifiEnabled(false);
        m_network->setWwanEnabled(false);
    } else {
        if (m_bluetooth && m_remembered && m_bluetoothWas) {
            m_bluetooth->setPowered(true);
        }
        if (!m_remembered || m_wifiWas) {
            m_network->setWifiEnabled(true);
        }
        if (m_remembered && m_wwanWas) {
            m_network->setWwanEnabled(true);
        }
        m_remembered = false;
    }
    KConfigGroup group(m_config, u"General"_s);
    group.writeEntry("AirplaneModeEnabled", on, KConfigBase::Notify);
    group.sync();
    follow();
}

HotspotBinding::HotspotBinding(NetworkStatus *network, QObject *parent)
    : SwitchBinding(u"hotspot"_s, u"Hotspot"_s, parent)
    , m_network(network)
{
    const auto follow = [this] {
        setState(m_network->available() && m_network->hasWifi() && m_network->wifiEnabled(), m_network->hotspot());
    };
    connect(m_network, &NetworkStatus::changed, this, follow);
    follow();
}

void HotspotBinding::switchSource(bool on)
{
    m_network->setHotspot(on);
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
    // PowerDevil may start after this process: read the profiles when it appears.
    auto *powerWatcher = new QDBusServiceWatcher(powerDevilService, session, QDBusServiceWatcher::WatchForRegistration, this);
    connect(powerWatcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        readProfiles();
    });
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

// ---- Notification hide delay --------------------------------------------------

HideDelayBinding::HideDelayBinding(QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(u"ticktockrc"_s))
{
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == u"Notifications"_s) {
            read();
        }
    });
    read();
}

void HideDelayBinding::reread()
{
    const double value = m_value;
    const bool available = m_available, untilDismissed = m_untilDismissed;
    QSignalBlocker blocker(this);
    read();
    blocker.unblock();
    if (value != m_value || available != m_available || untilDismissed != m_untilDismissed) {
        Q_EMIT changed();
    }
}

void HideDelayBinding::read()
{
    m_config->reparseConfiguration();
    // Notifications' schema installed: it owns the key (and its default, 5).
    m_available = !QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"config.kcfg/notificationssettings.kcfg"_s).isEmpty();
    const QString text = m_config->group(u"Notifications"_s).readEntry("HideDelay", u"5"_s);
    m_untilDismissed = text == u"until-dismissed"_s;
    bool number = false;
    const double seconds = text.toDouble(&number);
    m_value = m_untilDismissed ? maximum() : number ? qBound(minimum(), seconds, maximum()) : 5;
    Q_EMIT changed();
}

void HideDelayBinding::request(double seconds)
{
    if (!m_available) {
        return;
    }
    const int s = qRound(qBound(minimum(), seconds, maximum()));
    m_config->group(u"Notifications"_s).writeEntry("HideDelay", QString::number(s), KConfig::Notify);
    m_config->sync();
    read();
}
