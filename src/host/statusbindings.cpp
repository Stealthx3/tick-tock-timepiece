// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statusbindings.h"
#include "statussources.h"

#include <KConfigGroup>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QStandardPaths>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QLoggingCategory>

#include <memory>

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
const QString upowerPath = u"/org/freedesktop/UPower"_s;
const QString upowerInterface = u"org.freedesktop.UPower"_s;
const QString policyAgentService = u"org.kde.Solid.PowerManagement.PolicyAgent"_s;
const QString policyAgentPath = u"/org/kde/Solid/PowerManagement/PolicyAgent"_s;
const QString inhibitService = u"org.freedesktop.PowerManagement"_s;
const QString inhibitPath = u"/org/freedesktop/PowerManagement/Inhibit"_s;
const QString inhibitInterface = u"org.freedesktop.PowerManagement.Inhibit"_s;
const QString screenSaverService = u"org.freedesktop.ScreenSaver"_s;
const QString screenSaverPath = u"/ScreenSaver"_s;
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

// ---- Accessibility (missing tools 19) ----------------------------------------

namespace
{
const QString kded = u"org.kde.kded6"_s;
const QString screenReaderPath = u"/modules/screenreader"_s;
const QString screenReaderInterface = u"org.kde.screenreader"_s;
const QString kwin = u"org.kde.KWin"_s;
const QString effectsPath = u"/Effects"_s;
const QString effectsInterface = u"org.kde.kwin.Effects"_s;
}

ScreenReaderBinding::ScreenReaderBinding(QObject *parent, const QDBusConnection &bus)
    : SwitchBinding(u"screen-reader"_s, u"Screen reader"_s, parent)
    , m_bus(bus)
{
    // The module keeps its setting in kaccessrc [ScreenReader]: read it again
    // when it changes elsewhere (Meta+Alt+S, System Settings).
    m_watcher = KConfigWatcher::create(KSharedConfig::openConfig(u"kaccessrc"_s));
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, &ScreenReaderBinding::read);
    read();
}

void ScreenReaderBinding::read()
{
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(kded, screenReaderPath, screenReaderInterface, u"enabled"_s)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<bool> reply = *c;
        setState(reply.isValid(), reply.isValid() && reply.value());
    });
}

void ScreenReaderBinding::switchSource(bool on)
{
    QDBusMessage call = QDBusMessage::createMethodCall(kded, screenReaderPath, screenReaderInterface, u"setEnabled"_s);
    call << on;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        read();
    });
}

EffectBinding::EffectBinding(const QString &id, const QString &label, const QString &effect, QObject *parent, const QDBusConnection &bus)
    : SwitchBinding(id, label, parent)
    , m_effect(effect)
    , m_bus(bus)
{
    m_watcher = KConfigWatcher::create(KSharedConfig::openConfig(u"kwinrc"_s));
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == u"Plugins"_s) {
            read();
        }
    });
    read();
}

void EffectBinding::read()
{
    QDBusMessage call = QDBusMessage::createMethodCall(kwin, effectsPath, effectsInterface, u"isEffectLoaded"_s);
    call << m_effect;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<bool> reply = *c;
        setState(reply.isValid(), reply.isValid() && reply.value());
    });
}

void EffectBinding::switchSource(bool on)
{
    // Kept, as System Settings keeps it, so it holds after a restart.
    KConfigGroup plugins(KSharedConfig::openConfig(u"kwinrc"_s), u"Plugins"_s);
    plugins.writeEntry(m_effect + u"Enabled"_s, on, KConfigBase::Notify);
    plugins.sync();
    QDBusMessage call = QDBusMessage::createMethodCall(kwin, effectsPath, effectsInterface, on ? u"loadEffect"_s : u"unloadEffect"_s);
    call << m_effect;
    qCInfo(lcStatus) << m_effect << (on ? "on" : "off");
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        read();
    });
}

StickyKeysBinding::StickyKeysBinding(QObject *parent)
    : SwitchBinding(u"sticky-keys"_s, u"Sticky keys"_s, parent)
    , m_config(KSharedConfig::openConfig(u"kaccessrc"_s))
{
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == u"Keyboard"_s) {
            read();
        }
    });
    read();
}

void StickyKeysBinding::read()
{
    m_config->reparseConfiguration();
    setState(true, KConfigGroup(m_config, u"Keyboard"_s).readEntry("StickyKeys", false));
}

void StickyKeysBinding::switchSource(bool on)
{
    KConfigGroup keyboard(m_config, u"Keyboard"_s);
    keyboard.writeEntry("StickyKeys", on, KConfigBase::Notify);
    keyboard.sync();
    read();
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

    // The apps blocking sleep (PowerDevil's PolicyAgent), and the other
    // batteries as they come and go (UPower).
    session.connect(policyAgentService, policyAgentPath, policyAgentService, u"InhibitionsChanged"_s, this, SLOT(readInhibitions()));
    readInhibitions();
    QDBusConnection::systemBus().connect(upowerService, upowerPath, upowerInterface, u"DeviceAdded"_s, this, SLOT(readBatteries()));
    QDBusConnection::systemBus().connect(upowerService, upowerPath, upowerInterface, u"DeviceRemoved"_s, this, SLOT(readBatteries()));
    readBatteries();
}

PowerStatus::~PowerStatus()
{
    setKeepAwake(false);
}

QString PowerStatus::inhibitorName()
{
    return u"Tick-Tock"_s;
}

QString PowerStatus::batteryKind(uint type)
{
    switch (type) {
    case 5:
        return u"mouse"_s;
    case 6:
        return u"keyboard"_s;
    case 8:
        return u"phone"_s;
    case 10:
        return u"tablet"_s;
    case 12:
        return u"controller"_s;
    case 13:
        return u"pen"_s;
    case 14:
        return u"touchpad"_s;
    case 17:
        return u"headset"_s;
    case 18:
        return u"speakers"_s;
    case 19:
        return u"headphones"_s;
    case 22:
        return u"remote"_s;
    case 26:
        return u"watch"_s;
    case 0: // unknown
    case 1: // line power
    case 2: // the laptop's own battery
    case 3: // UPS
    case 4: // monitor
        return {};
    default:
        return u"device"_s;
    }
}

void PowerStatus::refresh()
{
    readInhibitions();
    readBatteries();
    readBattery();
}

void PowerStatus::setKeepAwake(bool on)
{
    if (on == m_wantAwake) {
        return;
    }
    qCInfo(lcStatus) << "keep awake" << on;
    m_wantAwake = on;
    if (on) {
        hold(inhibitService, inhibitPath, inhibitInterface, &m_sleepCookie);
        hold(screenSaverService, screenSaverPath, screenSaverService, &m_lockCookie);
    } else {
        const bool was = keepAwake();
        release(inhibitService, inhibitPath, inhibitInterface, &m_sleepCookie);
        release(screenSaverService, screenSaverPath, screenSaverService, &m_lockCookie);
        if (was) {
            Q_EMIT changed();
        }
    }
}

void PowerStatus::hold(const QString &service, const QString &path, const QString &interface, uint *cookie)
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, u"Inhibit"_s);
    call << inhibitorName() << u"Keep awake, from the Timepiece"_s;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, service, path, interface, cookie](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            qCWarning(lcStatus) << "cannot inhibit through" << service << reply.errorMessage();
            return;
        }
        const uint got = reply.arguments().first().toUInt();
        if (!m_wantAwake) {
            // Turned off before the answer came: lift it at once.
            QDBusMessage lift = QDBusMessage::createMethodCall(service, path, interface, u"UnInhibit"_s);
            lift << got;
            QDBusConnection::sessionBus().asyncCall(lift);
            return;
        }
        const bool was = keepAwake();
        *cookie = got == 0 ? 1 : got; // (a cookie of 0 is still a hold; lifting 1 then is harmless)
        if (keepAwake() != was || cookie == &m_lockCookie) {
            Q_EMIT changed();
        }
    });
}

void PowerStatus::release(const QString &service, const QString &path, const QString &interface, uint *cookie)
{
    if (*cookie == 0) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, u"UnInhibit"_s);
    call << *cookie;
    QDBusConnection::sessionBus().asyncCall(call);
    *cookie = 0;
}

void PowerStatus::readInhibitions()
{
    QDBusMessage call = QDBusMessage::createMethodCall(policyAgentService, policyAgentPath, policyAgentService, u"ListInhibitions"_s);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        QStringList apps;
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                QString app;
                QString reason;
                arg.beginStructure();
                arg >> app >> reason;
                arg.endStructure();
                if (!app.isEmpty() && app != inhibitorName() && !apps.contains(app)) {
                    apps << app;
                }
            }
            arg.endArray();
        }
        if (apps != m_inhibitors) {
            m_inhibitors = apps;
            Q_EMIT changed();
        }
    });
}

void PowerStatus::readBatteries()
{
    QDBusMessage call = QDBusMessage::createMethodCall(upowerService, upowerPath, upowerInterface, u"EnumerateDevices"_s);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<QList<QDBusObjectPath>> reply = *c;
        if (reply.isError()) {
            if (!m_batteries.isEmpty() || m_health >= 0) {
                m_batteries.clear();
                m_health = -1;
                Q_EMIT changed();
            }
            return;
        }
        // Each device's properties, read in turn; the list is set once all
        // have answered, in UPower's order.
        const QList<QDBusObjectPath> paths = reply.value();
        auto found = std::make_shared<QList<QVariantMap>>(paths.size());
        auto left = std::make_shared<int>(paths.size());
        auto health = std::make_shared<int>(-1);
        const auto finish = [this, found, health] {
            QVariantList batteries;
            for (const QVariantMap &b : std::as_const(*found)) {
                if (!b.isEmpty()) {
                    batteries << b;
                }
            }
            if (batteries != m_batteries || *health != m_health) {
                m_batteries = batteries;
                m_health = *health;
                Q_EMIT changed();
            }
        };
        if (paths.isEmpty()) {
            finish();
            return;
        }
        for (int i = 0; i < paths.size(); ++i) {
            QDBusMessage get = QDBusMessage::createMethodCall(upowerService, paths[i].path(), propertiesInterface, u"GetAll"_s);
            get << deviceInterface;
            auto *g = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(get), this);
            connect(g, &QDBusPendingCallWatcher::finished, this, [i, found, left, health, finish](QDBusPendingCallWatcher *d) {
                d->deleteLater();
                const QDBusPendingReply<QVariantMap> props = *d;
                if (!props.isError()) {
                    const QVariantMap p = props.value();
                    const uint type = p.value(u"Type"_s).toUInt();
                    if (type == 2 && p.value(u"PowerSupply"_s).toBool() && p.value(u"IsPresent"_s).toBool() && *health < 0) {
                        const double capacity = p.value(u"Capacity"_s).toDouble();
                        if (capacity > 0) {
                            *health = qRound(qMin(capacity, 100.0));
                        }
                    }
                    const QString kind = batteryKind(type);
                    const double percentage = p.value(u"Percentage"_s).toDouble();
                    if (!kind.isEmpty() && !p.value(u"PowerSupply"_s).toBool() && percentage > 0) {
                        QString name = p.value(u"Model"_s).toString().trimmed();
                        if (name.isEmpty()) {
                            name = kind.at(0).toUpper() + kind.mid(1);
                        }
                        (*found)[i] = QVariantMap{{u"name"_s, name}, {u"kind"_s, kind}, {u"percentage"_s, qRound(percentage)}};
                    }
                }
                if (--*left == 0) {
                    finish();
                }
            });
        }
    });
}

KeepAwakeBinding::KeepAwakeBinding(PowerStatus *power, QObject *parent)
    : SwitchBinding(u"keep-awake"_s, u"Keep awake"_s, parent)
    , m_power(power)
{
    const auto follow = [this] {
        setState(true, m_power->keepAwake());
    };
    connect(m_power, &PowerStatus::changed, this, follow);
    follow();
}

void KeepAwakeBinding::switchSource(bool on)
{
    m_power->setKeepAwake(on);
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
