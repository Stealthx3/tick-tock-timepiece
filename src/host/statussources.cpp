// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statussources.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCoreApplication>
#include <QRandomGenerator>
#include <QUuid>
#include <QLoggingCategory>
#include <QPointer>
#include <QThread>
#include <QThreadPool>
#include <QTimer>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSources, "ticktock.timepiece.sources")

using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, InterfaceMap>;
Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ManagedObjects)

namespace
{
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;

const QString nmService = u"org.freedesktop.NetworkManager"_s;
const QString nmPath = u"/org/freedesktop/NetworkManager"_s;
const QString nmActiveInterface = u"org.freedesktop.NetworkManager.Connection.Active"_s;
const QString nmDeviceInterface = u"org.freedesktop.NetworkManager.Device"_s;
const QString nmWirelessInterface = u"org.freedesktop.NetworkManager.Device.Wireless"_s;
const QString nmAccessPointInterface = u"org.freedesktop.NetworkManager.AccessPoint"_s;
const QString nmSettingsPath = u"/org/freedesktop/NetworkManager/Settings"_s;
const QString nmSettingsInterface = u"org.freedesktop.NetworkManager.Settings"_s;
const QString nmConnectionInterface = u"org.freedesktop.NetworkManager.Settings.Connection"_s;
constexpr uint nmDeviceTypeEthernet = 1;
constexpr uint nmDeviceTypeWifi = 2;
// NM_STATE_CONNECTED_LOCAL: below it, nothing beyond this machine is reachable.
constexpr uint nmConnectedLocal = 50;

const QString bluezService = u"org.bluez"_s;
const QString objectManagerInterface = u"org.freedesktop.DBus.ObjectManager"_s;
const QString adapterInterface = u"org.bluez.Adapter1"_s;
const QString deviceInterface = u"org.bluez.Device1"_s;

QVariantMap getAll(const QDBusConnection &bus, const QString &service, const QString &path, const QString &interface, bool *ok = nullptr)
{
    QDBusMessage get = QDBusMessage::createMethodCall(service, path, propertiesInterface, u"GetAll"_s);
    get << interface;
    const QDBusMessage reply = bus.call(get, QDBus::Block, 500);
    const bool good = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty();
    if (ok) {
        *ok = good;
    }
    return good ? qdbus_cast<QVariantMap>(reply.arguments().first()) : QVariantMap();
}

QList<QDBusObjectPath> paths(const QVariant &v)
{
    if (v.canConvert<QDBusArgument>()) {
        return qdbus_cast<QList<QDBusObjectPath>>(v.value<QDBusArgument>());
    }
    return v.value<QList<QDBusObjectPath>>();
}

void registerTypes()
{
    static const bool once = [] {
        qDBusRegisterMetaType<InterfaceMap>();
        qDBusRegisterMetaType<ManagedObjects>();
        return true;
    }();
    Q_UNUSED(once)
}

QDBusMessage callBlocking(const QDBusConnection &bus, const QString &service, const QString &path, const QString &interface, const QString &method,
                          const QVariantList &args = {})
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, method);
    call.setArguments(args);
    return bus.call(call, QDBus::Block, 500);
}

/// What NetworkStatus shows, as read from NetworkManager.
struct NetworkSnapshot {
    bool ok = false;
    bool wifiEnabled = false;
    bool offline = false;
    QString wifiName;
    QString vpnName;
    bool wwanEnabled = false;
    QString hotspotPath;
    QString wifiDevice;
    QString accessPoint; ///< What the Wi-Fi device is connected to.
    int wifiStrength = -1;
    bool hasWired = false; ///< An Ethernet device exists.
    bool wiredActive = false; ///< A wired connection is active.
    QStringList watch; ///< Paths to re-read on (NetworkManager, its active connections).
};

/// Reads NetworkManager with blocking calls (500 ms each): run off the GUI
/// thread, so a slow or hung NetworkManager never freezes The Timepiece.
NetworkSnapshot readNetwork(const QDBusConnection &bus, const QString &hotspotName)
{
    NetworkSnapshot s;
    const QVariantMap nm = getAll(bus, nmService, nmPath, nmService, &s.ok);
    if (!s.ok) {
        return s;
    }
    s.watch << nmPath;
    s.wifiEnabled = nm.value(u"WirelessEnabled"_s).toBool() && nm.value(u"WirelessHardwareEnabled"_s, true).toBool();
    s.offline = nm.value(u"State"_s).toUInt() < nmConnectedLocal;
    s.wwanEnabled = nm.value(u"WwanEnabled"_s).toBool();
    // The first Wi-Fi device, for the network list and connecting, and
    // whether there is wired hardware (the network glyph shows while any
    // network device exists; the maintainer, 2026-12-13).
    for (const QDBusObjectPath &d : paths(nm.value(u"Devices"_s))) {
        const uint type = getAll(bus, nmService, d.path(), nmDeviceInterface).value(u"DeviceType"_s).toUInt();
        if (type == nmDeviceTypeWifi && s.wifiDevice.isEmpty()) {
            s.wifiDevice = d.path();
            const QString ap = getAll(bus, nmService, d.path(), nmWirelessInterface).value(u"ActiveAccessPoint"_s).value<QDBusObjectPath>().path();
            if (!ap.isEmpty() && ap != u"/"_s) {
                bool ok = false;
                const QVariantMap p = getAll(bus, nmService, ap, nmAccessPointInterface, &ok);
                if (ok) {
                    s.accessPoint = ap;
                    s.wifiStrength = int(p.value(u"Strength"_s).toUInt());
                }
            }
        } else if (type == nmDeviceTypeEthernet) {
            s.hasWired = true;
        }
    }
    for (const QDBusObjectPath &p : paths(nm.value(u"ActiveConnections"_s))) {
        s.watch << p.path();
        const QVariantMap c = getAll(bus, nmService, p.path(), nmActiveInterface);
        const QString type = c.value(u"Type"_s).toString();
        const QString id = c.value(u"Id"_s).toString();
        if (type == u"802-11-wireless"_s && !hotspotName.isEmpty() && id == hotspotName) {
            s.hotspotPath = p.path(); // the hotspot is not the network joined
        } else if (type == u"802-11-wireless"_s && s.wifiName.isEmpty()) {
            s.wifiName = id;
        }
        if (type == u"802-3-ethernet"_s) {
            s.wiredActive = true;
        }
        if ((c.value(u"Vpn"_s).toBool() || type == u"vpn"_s || type == u"wireguard"_s) && s.vpnName.isEmpty()) {
            s.vpnName = id.isEmpty() ? u"VPN"_s : id;
        }
    }
    return s;
}

/// How long property changes are gathered before one re-read (a BLE scan or a
/// signal-strength storm would otherwise read back to back).
constexpr int readDebounceMs = 200;
} // namespace

// ---- NetworkManager ---------------------------------------------------------

NetworkStatus::NetworkStatus(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    registerTypes();
    auto *w = new QDBusServiceWatcher(nmService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_watched.clear(); // a new owner: subscribe again
        scheduleRead();
    });
    // Older NetworkManager signals its state on its own interface too.
    m_bus.connect(nmService, nmPath, nmService, u"StateChanged"_s, this, SLOT(scheduleRead()));
    // One match for the whole service, not one per object path (ActiveConnection
    // paths come and go with every activation): filtered in onPropertiesChanged().
    m_bus.connect(nmService, QString(), propertiesInterface, u"PropertiesChanged"_s, this, SLOT(onPropertiesChanged(QDBusMessage)));
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(readDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &NetworkStatus::read);
    read(); // off the GUI thread: the first values arrive a moment later
}

void NetworkStatus::scheduleRead()
{
    if (!m_debounce.isActive()) {
        m_debounce.start();
    }
}

void NetworkStatus::onPropertiesChanged(const QDBusMessage &message)
{
    const QString interface = message.arguments().value(0).toString();
    // The signal's strength comes with it: nothing to read again.
    if (interface == nmAccessPointInterface) {
        if (message.path() == m_accessPoint) {
            const QVariantMap values = qdbus_cast<QVariantMap>(message.arguments().value(1));
            if (values.contains(u"Strength"_s)) {
                setWifiStrength(int(values.value(u"Strength"_s).toUInt()));
            }
        }
        return;
    }
    // Roaming to another access point of the same network.
    if (interface == nmWirelessInterface) {
        if (message.path() == m_wifiDevice && qdbus_cast<QVariantMap>(message.arguments().value(1)).contains(u"ActiveAccessPoint"_s)) {
            scheduleRead();
        }
        return;
    }
    if ((interface == nmService || interface == nmActiveInterface) && m_watched.contains(message.path())) {
        scheduleRead();
    }
}

void NetworkStatus::setWifiStrength(int strength)
{
    if (strength == m_wifiStrength) {
        return;
    }
    m_wifiStrength = strength;
    Q_EMIT wifiStrengthChanged();
}

void NetworkStatus::read()
{
    if (m_reading) {
        m_readAgain = true;
        return;
    }
    m_reading = true;
    const QPointer<NetworkStatus> self(this);
    const QDBusConnection bus = m_bus;
    const QString hotspotName = this->hotspotName();
    QThreadPool::globalInstance()->start([self, bus, hotspotName] {
        const NetworkSnapshot s = readNetwork(bus, hotspotName);
        // Back on the GUI thread; `self` is only looked at there.
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, s] {
                if (!self) {
                    return;
                }
                NetworkStatus *n = self.data();
                n->m_reading = false;
                // Only what is active now: paths that went away drop out.
                n->m_watched = QSet<QString>(s.watch.cbegin(), s.watch.cend());
                n->m_accessPoint = s.accessPoint;
                n->setWifiStrength(s.wifiStrength);
                bool changed = false;
                if (s.wifiDevice != n->m_wifiDevice || s.hasWired != n->m_hasWired || s.wiredActive != n->m_wiredActive) {
                    n->m_wifiDevice = s.wifiDevice;
                    n->m_hasWired = s.hasWired;
                    n->m_wiredActive = s.wiredActive;
                    qCInfo(lcSources) << "network devices: wifi" << !s.wifiDevice.isEmpty() << "wired" << s.hasWired << "wired active" << s.wiredActive;
                    changed = true;
                }
                if (s.ok != n->m_available || s.wifiEnabled != n->m_wifiEnabled || (s.ok && s.offline) != n->m_offline || s.wifiName != n->m_wifiName
                    || s.vpnName != n->m_vpnName || s.wwanEnabled != n->m_wwanEnabled || s.hotspotPath != n->m_hotspotPath) {
                    n->m_wwanEnabled = s.wwanEnabled;
                    n->m_hotspotPath = s.hotspotPath;
                    n->m_available = s.ok;
                    n->m_wifiEnabled = s.wifiEnabled;
                    n->m_offline = s.ok && s.offline;
                    n->m_wifiName = s.wifiName;
                    n->m_vpnName = s.vpnName;
                    qCInfo(lcSources) << "network: available" << n->m_available << "wifi" << n->m_wifiEnabled << n->m_wifiName << "offline" << n->m_offline
                                      << "vpn" << n->m_vpnName;
                    changed = true;
                }
                if (changed) {
                    Q_EMIT n->changed();
                }
                if (n->m_readAgain) {
                    n->m_readAgain = false;
                    n->scheduleRead();
                }
            },
            Qt::QueuedConnection);
    });
}

namespace
{
/// The saved connections' Wi-Fi names, by connection path.
QMap<QString, QByteArray> savedSsids(const QDBusConnection &bus)
{
    QMap<QString, QByteArray> out;
    const QDBusMessage list = callBlocking(bus, nmService, nmSettingsPath, nmSettingsInterface, u"ListConnections"_s);
    if (list.type() != QDBusMessage::ReplyMessage || list.arguments().isEmpty()) {
        return out;
    }
    for (const QDBusObjectPath &c : paths(list.arguments().first())) {
        const QDBusMessage settings = callBlocking(bus, nmService, c.path(), nmConnectionInterface, u"GetSettings"_s);
        if (settings.type() == QDBusMessage::ReplyMessage && !settings.arguments().isEmpty()) {
            const QByteArray ssid = qdbus_cast<InterfaceMap>(settings.arguments().first()).value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray();
            if (!ssid.isEmpty()) {
                out.insert(c.path(), ssid);
            }
        }
    }
    return out;
}

/// The networks in range on `device`, as NetworkStatus::networks describes
/// them. Blocking calls (500 ms each): run off the GUI thread.
QVariantList readNetworks(const QDBusConnection &bus, const QString &device)
{
    QVariantList out;
    QSet<QByteArray> known;
    for (const QByteArray &ssid : savedSsids(bus)) {
        known.insert(ssid);
    }
    const QVariantMap wireless = getAll(bus, nmService, device, nmWirelessInterface);
    const QString activeAp = wireless.value(u"ActiveAccessPoint"_s).value<QDBusObjectPath>().path();
    QMap<QByteArray, QVariantMap> bySsid;
    for (const QDBusObjectPath &ap : paths(wireless.value(u"AccessPoints"_s))) {
        const QVariantMap p = getAll(bus, nmService, ap.path(), nmAccessPointInterface);
        const QByteArray ssid = p.value(u"Ssid"_s).toByteArray();
        if (ssid.isEmpty()) {
            continue; // hidden networks are not listed
        }
        const int strength = int(p.value(u"Strength"_s).toUInt());
        const bool active = ap.path() == activeAp;
        QVariantMap &n = bySsid[ssid];
        if (n.isEmpty() || strength > n.value(u"strength"_s).toInt() || active) {
            const bool wasActive = n.value(u"active"_s).toBool();
            n = {{u"ssid"_s, QString::fromUtf8(ssid)},
                 {u"strength"_s, strength},
                 {u"secured"_s, p.value(u"WpaFlags"_s).toUInt() != 0 || p.value(u"RsnFlags"_s).toUInt() != 0 || (p.value(u"Flags"_s).toUInt() & 1)},
                 {u"active"_s, active || wasActive},
                 {u"known"_s, known.contains(ssid)}};
        }
    }
    for (const QVariantMap &n : std::as_const(bySsid)) {
        out << n;
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value(u"active"_s).toBool() != y.value(u"active"_s).toBool()) {
            return x.value(u"active"_s).toBool();
        }
        return x.value(u"strength"_s).toInt() > y.value(u"strength"_s).toInt();
    });
    return out;
}

/// Asks `device` for a scan and waits until it is done (LastScan changes),
/// at most `maxMs`. The access points listed right after RequestScan are
/// the ones from before it, which while connected can be the connected
/// one alone (LW-16). A refused request (NetworkManager rate-limits
/// scans: one just ran) or a device without LastScan does not wait.
/// Blocking: run off the GUI thread.
void scanAndWait(const QDBusConnection &bus, const QString &device, int maxMs)
{
    const auto lastScan = [&]() -> std::optional<qint64> {
        const QVariantMap p = getAll(bus, nmService, device, nmWirelessInterface);
        if (!p.contains(u"LastScan"_s)) {
            return std::nullopt;
        }
        return p.value(u"LastScan"_s).toLongLong();
    };
    const std::optional<qint64> before = lastScan();
    QDBusMessage request = QDBusMessage::createMethodCall(nmService, device, nmWirelessInterface, u"RequestScan"_s);
    request << QVariantMap();
    const QDBusMessage reply = bus.call(request, QDBus::Block, 2000);
    if (!before || reply.type() == QDBusMessage::ErrorMessage) {
        return;
    }
    constexpr int stepMs = 250;
    for (int waited = 0; waited < maxMs; waited += stepMs) {
        QThread::msleep(stepMs);
        if (lastScan() != before) {
            return;
        }
    }
}

/// The call that connects `device` to the network named `ssid`: its saved
/// connection, or a new one. Blocking lookups: run off the GUI thread.
QDBusMessage connectCall(const QDBusConnection &bus, const QString &device, const QByteArray &ssid, bool *isNew)
{
    QString saved;
    const QMap<QString, QByteArray> ssids = savedSsids(bus);
    for (auto it = ssids.cbegin(); it != ssids.cend(); ++it) {
        if (it.value() == ssid) {
            saved = it.key();
            break;
        }
    }
    // The strongest access point with that name.
    const QVariantMap wireless = getAll(bus, nmService, device, nmWirelessInterface);
    QString ap;
    int bestStrength = -1;
    for (const QDBusObjectPath &p : paths(wireless.value(u"AccessPoints"_s))) {
        const QVariantMap props = getAll(bus, nmService, p.path(), nmAccessPointInterface);
        if (props.value(u"Ssid"_s).toByteArray() == ssid && int(props.value(u"Strength"_s).toUInt()) > bestStrength) {
            ap = p.path();
            bestStrength = int(props.value(u"Strength"_s).toUInt());
        }
    }
    const QDBusObjectPath dev(device);
    const QDBusObjectPath specific(ap.isEmpty() ? u"/"_s : ap);
    QDBusMessage call;
    *isNew = saved.isEmpty();
    if (!saved.isEmpty()) {
        call = QDBusMessage::createMethodCall(nmService, nmPath, nmService, u"ActivateConnection"_s);
        call << QVariant::fromValue(QDBusObjectPath(saved)) << QVariant::fromValue(dev) << QVariant::fromValue(specific);
    } else {
        // A new connection: NetworkManager asks for the password through
        // the session's secret agent (Plasma's, in a Plasma session).
        InterfaceMap settings;
        settings[u"802-11-wireless"_s] = QVariantMap{{u"ssid"_s, ssid}};
        call = QDBusMessage::createMethodCall(nmService, nmPath, nmService, u"AddAndActivateConnection"_s);
        call << QVariant::fromValue(settings) << QVariant::fromValue(dev) << QVariant::fromValue(specific);
    }
    return call;
}
} // namespace

void NetworkStatus::scan()
{
    if (m_scanning) {
        return;
    }
    if (m_wifiDevice.isEmpty()) {
        if (!m_networks.isEmpty()) {
            m_networks.clear();
            Q_EMIT networksChanged();
        }
        return;
    }
    m_scanning = true;
    m_networks.clear(); // never the older list (decision 46)
    Q_EMIT networksChanged();
    const QPointer<NetworkStatus> self(this);
    const QDBusConnection bus = m_bus;
    const QString device = m_wifiDevice;
    QThreadPool::globalInstance()->start([self, bus, device] {
        // A fresh scan first, so the list holds every network in range.
        scanAndWait(bus, device, 6000);
        const QVariantList list = readNetworks(bus, device);
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, list] {
                if (!self) {
                    return;
                }
                self->m_scanning = false;
                self->m_networks = list;
                qCInfo(lcSources) << "network:" << list.size() << "networks in range";
                Q_EMIT self->networksChanged();
            },
            Qt::QueuedConnection);
    });
}

void NetworkStatus::setWifiEnabled(bool on)
{
    QDBusMessage set = QDBusMessage::createMethodCall(nmService, nmPath, propertiesInterface, u"Set"_s);
    set << nmService << u"WirelessEnabled"_s << QVariant::fromValue(QDBusVariant(on));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(set), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, on](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (c->isError()) {
            qCWarning(lcSources) << "network: cannot switch Wi-Fi" << (on ? "on:" : "off:") << c->error().message();
        }
        scheduleRead();
    });
}

void NetworkStatus::disconnectVpn()
{
    const QDBusConnection bus = m_bus;
    QThreadPool::globalInstance()->start([bus] {
        bool ok = false;
        const QVariantMap nm = getAll(bus, nmService, nmPath, nmService, &ok);
        const auto active = qdbus_cast<QList<QDBusObjectPath>>(nm.value(u"ActiveConnections"_s));
        for (const QDBusObjectPath &p : active) {
            const QVariantMap c = getAll(bus, nmService, p.path(), nmActiveInterface);
            const QString type = c.value(u"Type"_s).toString();
            if (c.value(u"Vpn"_s).toBool() || type == u"vpn"_s || type == u"wireguard"_s) {
                QDBusMessage call = QDBusMessage::createMethodCall(nmService, nmPath, nmService, u"DeactivateConnection"_s);
                call << QVariant::fromValue(p);
                QDBusConnection(bus).asyncCall(call);
            }
        }
    });
}

QString NetworkStatus::hotspotName() const
{
    // plasma-nm's default: the login name and "-hotspot".
    const QString fallback = qEnvironmentVariable("USER", u"tick-tock"_s) + u"-hotspot"_s;
    return KConfigGroup(KSharedConfig::openConfig(u"plasma-nm"_s), u"General"_s).readEntry("HotspotName", fallback);
}

QString NetworkStatus::hotspotPassword() const
{
    return KConfigGroup(KSharedConfig::openConfig(u"plasma-nm"_s), u"General"_s).readEntry("HotspotPassword", QString());
}

void NetworkStatus::setWwanEnabled(bool on)
{
    QDBusMessage set = QDBusMessage::createMethodCall(nmService, nmPath, propertiesInterface, u"Set"_s);
    set << nmService << u"WwanEnabled"_s << QVariant::fromValue(QDBusVariant(on));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(set), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        scheduleRead();
    });
}

void NetworkStatus::setHotspot(bool on)
{
    if (!on) {
        if (m_hotspotPath.isEmpty()) {
            return;
        }
        QDBusMessage call = QDBusMessage::createMethodCall(nmService, nmPath, nmService, u"DeactivateConnection"_s);
        call << QVariant::fromValue(QDBusObjectPath(m_hotspotPath));
        qCInfo(lcSources) << "network: hotspot off";
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            scheduleRead();
        });
        return;
    }
    if (m_wifiDevice.isEmpty() || !m_hotspotPath.isEmpty()) {
        return;
    }
    // Plasma's name and password; a password made as Plasma makes it (26
    // hex digits, from the system's secure random source) when none is
    // kept, and kept for both.
    KConfigGroup group(KSharedConfig::openConfig(u"plasma-nm"_s), u"General"_s);
    QString password = group.readEntry("HotspotPassword", QString());
    if (password.isEmpty()) {
        for (int i = 0; i < 26; ++i) {
            password += QString::number(QRandomGenerator::system()->bounded(16), 16).toUpper();
        }
        group.writeEntry("HotspotPassword", password, KConfigBase::Notify);
        group.sync();
    }
    const QString name = hotspotName();
    InterfaceMap settings;
    settings[u"connection"_s] = QVariantMap{{u"id"_s, name}, {u"type"_s, u"802-11-wireless"_s},
                                            {u"uuid"_s, QUuid::createUuid().toString(QUuid::WithoutBraces)}, {u"autoconnect"_s, false}};
    settings[u"802-11-wireless"_s] = QVariantMap{{u"ssid"_s, name.toUtf8()}, {u"mode"_s, u"ap"_s}};
    settings[u"802-11-wireless-security"_s] = QVariantMap{{u"key-mgmt"_s, u"wpa-psk"_s}, {u"psk"_s, password}};
    settings[u"ipv4"_s] = QVariantMap{{u"method"_s, u"shared"_s}};
    settings[u"ipv6"_s] = QVariantMap{{u"method"_s, u"ignore"_s}};
    QDBusMessage call = QDBusMessage::createMethodCall(nmService, nmPath, nmService, u"AddAndActivateConnection2"_s);
    call << QVariant::fromValue(settings) << QVariant::fromValue(QDBusObjectPath(m_wifiDevice)) << QVariant::fromValue(QDBusObjectPath(u"/"_s))
         << QVariantMap{{u"persist"_s, u"volatile"_s}};
    qCInfo(lcSources) << "network: hotspot on";
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (c->isError()) {
            qCWarning(lcSources) << "network: cannot start the hotspot:" << c->error().message();
        }
        scheduleRead();
    });
}

void NetworkStatus::readVpns()
{
    const QPointer<NetworkStatus> self(this);
    const QDBusConnection bus = m_bus;
    QThreadPool::globalInstance()->start([self, bus] {
        QVariantList vpns;
        const QDBusMessage list = callBlocking(bus, nmService, nmSettingsPath, nmSettingsInterface, u"ListConnections"_s);
        if (list.type() == QDBusMessage::ReplyMessage && !list.arguments().isEmpty()) {
            for (const QDBusObjectPath &c : paths(list.arguments().first())) {
                const QDBusMessage settings = callBlocking(bus, nmService, c.path(), nmConnectionInterface, u"GetSettings"_s);
                if (settings.type() != QDBusMessage::ReplyMessage || settings.arguments().isEmpty()) {
                    continue;
                }
                const QVariantMap connection = qdbus_cast<InterfaceMap>(settings.arguments().first()).value(u"connection"_s);
                const QString type = connection.value(u"type"_s).toString();
                if (type == u"vpn"_s || type == u"wireguard"_s) {
                    vpns << QVariantMap{{u"path"_s, c.path()}, {u"name"_s, connection.value(u"id"_s).toString()}};
                }
            }
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, vpns] {
                if (!self) {
                    return;
                }
                QVariantList marked;
                for (const QVariant &v : vpns) {
                    QVariantMap m = v.toMap();
                    m.insert(u"active"_s, m.value(u"name"_s).toString() == self->m_vpnName);
                    marked << m;
                }
                if (marked != self->m_vpns) {
                    self->m_vpns = marked;
                    Q_EMIT self->changed();
                }
            },
            Qt::QueuedConnection);
    });
}

void NetworkStatus::activate(const QString &path)
{
    QDBusMessage call = QDBusMessage::createMethodCall(nmService, nmPath, nmService, u"ActivateConnection"_s);
    call << QVariant::fromValue(QDBusObjectPath(path)) << QVariant::fromValue(QDBusObjectPath(u"/"_s)) << QVariant::fromValue(QDBusObjectPath(u"/"_s));
    qCInfo(lcSources) << "network: activating" << path;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, path](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (c->isError()) {
            qCWarning(lcSources) << "network: cannot activate" << path << c->error().message();
        }
        scheduleRead();
    });
}

void NetworkStatus::connectTo(const QString &name)
{
    if (m_wifiDevice.isEmpty()) {
        return;
    }
    const QPointer<NetworkStatus> self(this);
    const QDBusConnection bus = m_bus;
    const QString device = m_wifiDevice;
    QThreadPool::globalInstance()->start([self, bus, device, name] {
        bool isNew = false;
        const QDBusMessage call = connectCall(bus, device, name.toUtf8(), &isNew);
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, call, name, isNew] {
                if (!self) {
                    return;
                }
                qCInfo(lcSources) << "network: connecting to" << name << (isNew ? "(new)" : "(saved)");
                auto *w = new QDBusPendingCallWatcher(self->m_bus.asyncCall(call), self.data());
                QObject::connect(w, &QDBusPendingCallWatcher::finished, self.data(), [name](QDBusPendingCallWatcher *c) {
                    c->deleteLater();
                    if (c->isError()) {
                        qCWarning(lcSources) << "network: cannot connect to" << name << c->error().message();
                    }
                });
            },
            Qt::QueuedConnection);
    });
}

// ---- BlueZ ------------------------------------------------------------------

BluetoothStatus::BluetoothStatus(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    registerTypes();
    auto *w = new QDBusServiceWatcher(bluezService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_watched.clear();
        scheduleRead();
    });
    m_bus.connect(bluezService, u"/"_s, objectManagerInterface, u"InterfacesAdded"_s, this, SLOT(scheduleRead()));
    m_bus.connect(bluezService, u"/"_s, objectManagerInterface, u"InterfacesRemoved"_s, this, SLOT(scheduleRead()));
    // One match for the whole service (see NetworkStatus), filtered in onPropertiesChanged().
    m_bus.connect(bluezService, QString(), propertiesInterface, u"PropertiesChanged"_s, this, SLOT(onPropertiesChanged(QDBusMessage)));
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(readDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &BluetoothStatus::read);
    read();
}

void BluetoothStatus::scheduleRead()
{
    if (!m_debounce.isActive()) {
        m_debounce.start();
    }
}

void BluetoothStatus::onPropertiesChanged(const QDBusMessage &message)
{
    const QString interface = message.arguments().value(0).toString();
    if (interface == adapterInterface) {
        if (m_watched.contains(message.path())) {
            scheduleRead();
        }
        return;
    }
    if (interface != deviceInterface) {
        return;
    }
    // Devices seen during discovery (random addresses, signal strength) are not
    // ours: only paired or connected ones, or one that has just become paired.
    const QVariantMap changed = qdbus_cast<QVariantMap>(message.arguments().value(1));
    const bool relevantKey = changed.isEmpty() || changed.contains(u"Paired"_s) || changed.contains(u"Connected"_s) || changed.contains(u"Alias"_s);
    if (relevantKey && (m_watched.contains(message.path()) || changed.value(u"Paired"_s).toBool())) {
        scheduleRead();
    }
}

void BluetoothStatus::read()
{
    if (m_reading) {
        m_readAgain = true;
        return;
    }
    m_reading = true;
    // Without blocking: a slow or hung BlueZ never freezes The Timepiece.
    QDBusMessage call = QDBusMessage::createMethodCall(bluezService, u"/"_s, objectManagerInterface, u"GetManagedObjects"_s);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 500), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *pending) {
        pending->deleteLater();
        m_reading = false;
        applyObjects(pending->reply());
        if (m_readAgain) {
            m_readAgain = false;
            scheduleRead();
        }
    });
}

void BluetoothStatus::applyObjects(const QDBusMessage &reply)
{
    bool available = false;
    bool powered = false;
    QStringList connected;
    QVariantList devices;
    QStringList adapters;
    QSet<QString> watched;
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const ManagedObjects objects = qdbus_cast<ManagedObjects>(reply.arguments().first());
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            const QString path = it.key().path();
            if (it.value().contains(adapterInterface)) {
                available = true;
                adapters << path;
                powered = powered || it.value().value(adapterInterface).value(u"Powered"_s).toBool();
                watched.insert(path);
            }
            if (it.value().contains(deviceInterface)) {
                const QVariantMap d = it.value().value(deviceInterface);
                if (d.value(u"Paired"_s).toBool() || d.value(u"Connected"_s).toBool()) {
                    watched.insert(path);
                }
                const QString alias = d.value(u"Alias"_s).toString();
                const QString name = alias.isEmpty() ? d.value(u"Address"_s).toString() : alias;
                if (d.value(u"Connected"_s).toBool()) {
                    connected << name;
                }
                if (d.value(u"Paired"_s).toBool()) {
                    devices << QVariantMap{{u"path"_s, path}, {u"name"_s, name}, {u"connected"_s, d.value(u"Connected"_s).toBool()}};
                }
            }
        }
    }
    connected.sort(Qt::CaseInsensitive);
    std::sort(devices.begin(), devices.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(u"name"_s).toString().compare(b.toMap().value(u"name"_s).toString(), Qt::CaseInsensitive) < 0;
    });
    m_adapters = adapters;
    m_watched = watched;
    if (available == m_available && powered == m_powered && connected == m_connected && devices == m_devices) {
        return;
    }
    m_available = available;
    m_powered = powered;
    m_connected = connected;
    m_devices = devices;
    qCInfo(lcSources) << "bluetooth: available" << m_available << "powered" << m_powered << "connected" << m_connected;
    Q_EMIT changed();
}

void BluetoothStatus::setPowered(bool on)
{
    for (const QString &adapter : std::as_const(m_adapters)) {
        QDBusMessage set = QDBusMessage::createMethodCall(bluezService, adapter, propertiesInterface, u"Set"_s);
        set << adapterInterface << u"Powered"_s << QVariant::fromValue(QDBusVariant(on));
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(set), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, on](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            if (c->isError()) {
                qCWarning(lcSources) << "bluetooth: cannot switch" << (on ? "on:" : "off:") << c->error().message();
            }
            scheduleRead();
        });
    }
}

void BluetoothStatus::toggleDevice(const QString &path)
{
    for (const QVariant &v : std::as_const(m_devices)) {
        const QVariantMap d = v.toMap();
        if (d.value(u"path"_s).toString() != path) {
            continue;
        }
        const bool connected = d.value(u"connected"_s).toBool();
        qCInfo(lcSources) << "bluetooth:" << (connected ? "disconnecting" : "connecting") << d.value(u"name"_s).toString();
        QDBusMessage call = QDBusMessage::createMethodCall(bluezService, path, deviceInterface, connected ? u"Disconnect"_s : u"Connect"_s);
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 30000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            if (c->isError()) {
                qCWarning(lcSources) << "bluetooth:" << c->error().message();
            }
            scheduleRead();
        });
        return;
    }
}
