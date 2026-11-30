// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "statussources.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>
#include <QTimer>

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

// Re-read on any property change of `path`, once per path.
void watch(QDBusConnection &bus, QSet<QString> &watched, const QString &service, const QString &path, QObject *receiver)
{
    if (watched.contains(path)) {
        return;
    }
    watched.insert(path);
    bus.connect(service, path, propertiesInterface, u"PropertiesChanged"_s, receiver, SLOT(scheduleRead()));
}
} // namespace

// ---- NetworkManager ---------------------------------------------------------

NetworkStatus::NetworkStatus(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *w = new QDBusServiceWatcher(nmService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_watched.clear(); // a new owner: subscribe again
        scheduleRead();
    });
    // Older NetworkManager signals its state on its own interface too.
    m_bus.connect(nmService, nmPath, nmService, u"StateChanged"_s, this, SLOT(scheduleRead()));
    read();
}

void NetworkStatus::scheduleRead()
{
    if (!m_readPending) {
        m_readPending = true;
        QTimer::singleShot(0, this, &NetworkStatus::read);
    }
}

void NetworkStatus::read()
{
    m_readPending = false;
    bool ok = false;
    const QVariantMap nm = getAll(m_bus, nmService, nmPath, nmService, &ok);
    bool wifiEnabled = false;
    bool offline = false;
    QString wifiName;
    QString vpnName;
    if (ok) {
        watch(m_bus, m_watched, nmService, nmPath, this);
        wifiEnabled = nm.value(u"WirelessEnabled"_s).toBool() && nm.value(u"WirelessHardwareEnabled"_s, true).toBool();
        offline = nm.value(u"State"_s).toUInt() < nmConnectedLocal;
        for (const QDBusObjectPath &p : paths(nm.value(u"ActiveConnections"_s))) {
            watch(m_bus, m_watched, nmService, p.path(), this);
            const QVariantMap c = getAll(m_bus, nmService, p.path(), nmActiveInterface);
            const QString type = c.value(u"Type"_s).toString();
            const QString id = c.value(u"Id"_s).toString();
            if (type == u"802-11-wireless"_s && wifiName.isEmpty()) {
                wifiName = id;
            }
            if ((c.value(u"Vpn"_s).toBool() || type == u"vpn"_s || type == u"wireguard"_s) && vpnName.isEmpty()) {
                vpnName = id.isEmpty() ? u"VPN"_s : id;
            }
        }
    }
    if (ok == m_available && wifiEnabled == m_wifiEnabled && offline == m_offline && wifiName == m_wifiName && vpnName == m_vpnName) {
        return;
    }
    m_available = ok;
    m_wifiEnabled = wifiEnabled;
    m_offline = ok && offline;
    m_wifiName = wifiName;
    m_vpnName = vpnName;
    qCInfo(lcSources) << "network: available" << m_available << "wifi" << m_wifiEnabled << m_wifiName << "offline" << m_offline << "vpn" << m_vpnName;
    Q_EMIT changed();
}

// ---- BlueZ ------------------------------------------------------------------

BluetoothStatus::BluetoothStatus(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ManagedObjects>();
    auto *w = new QDBusServiceWatcher(bluezService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_watched.clear();
        scheduleRead();
    });
    m_bus.connect(bluezService, u"/"_s, objectManagerInterface, u"InterfacesAdded"_s, this, SLOT(scheduleRead()));
    m_bus.connect(bluezService, u"/"_s, objectManagerInterface, u"InterfacesRemoved"_s, this, SLOT(scheduleRead()));
    read();
}

void BluetoothStatus::scheduleRead()
{
    if (!m_readPending) {
        m_readPending = true;
        QTimer::singleShot(0, this, &BluetoothStatus::read);
    }
}

void BluetoothStatus::read()
{
    m_readPending = false;
    QDBusMessage call = QDBusMessage::createMethodCall(bluezService, u"/"_s, objectManagerInterface, u"GetManagedObjects"_s);
    const QDBusMessage reply = m_bus.call(call, QDBus::Block, 500);
    bool available = false;
    bool powered = false;
    QStringList connected;
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        const ManagedObjects objects = qdbus_cast<ManagedObjects>(reply.arguments().first());
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            const QString path = it.key().path();
            if (it.value().contains(adapterInterface)) {
                available = true;
                powered = powered || it.value().value(adapterInterface).value(u"Powered"_s).toBool();
                watch(m_bus, m_watched, bluezService, path, this);
            }
            if (it.value().contains(deviceInterface)) {
                const QVariantMap d = it.value().value(deviceInterface);
                watch(m_bus, m_watched, bluezService, path, this);
                if (d.value(u"Connected"_s).toBool()) {
                    const QString name = d.value(u"Alias"_s).toString();
                    connected << (name.isEmpty() ? d.value(u"Address"_s).toString() : name);
                }
            }
        }
    }
    connected.sort(Qt::CaseInsensitive);
    if (available == m_available && powered == m_powered && connected == m_connected) {
        return;
    }
    m_available = available;
    m_powered = powered;
    m_connected = connected;
    qCInfo(lcSources) << "bluetooth: available" << m_available << "powered" << m_powered << "connected" << m_connected;
    Q_EMIT changed();
}
