// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The status sources (statussources.h) against stand-in NetworkManager and
// BlueZ services on a private session bus (run under dbus-run-session). The
// stand-ins live on their own connection in their own thread, so the sources'
// blocking calls are answered.

#include "statusbindings.h"
#include "statussources.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QStandardPaths>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVirtualObject>
#include <QMutex>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <functional>

using namespace Qt::StringLiterals;

using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, InterfaceMap>;
Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ManagedObjects)

namespace
{
const QString nmPath = u"/org/freedesktop/NetworkManager"_s;
const QString activeInterface = u"org.freedesktop.NetworkManager.Connection.Active"_s;

/// Answers GetAll (per path and interface) and GetManagedObjects from a table
/// the test changes; sends PropertiesChanged on request.
class StandIn : public QDBusVirtualObject
{
    Q_OBJECT
public:
    QMutex lock;
    /// Run (with `lock` held) 600 ms after a RequestScan, as a scan ends later.
    std::function<void()> scanDone;
    QMap<QString, QMap<QString, QVariantMap>> properties; // path -> interface -> properties
    ManagedObjects objects;
    QMap<QString, InterfaceMap> connectionSettings; // saved connection path -> settings
    QStringList calls; // "Member path [args]"
    QMap<QString, int> getAllCount; // path -> GetAll calls
    int managedCount = 0; // GetManagedObjects calls

    QString introspect(const QString &) const override
    {
        return {};
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        QMutexLocker l(&lock);
        if (message.member() == u"GetAll"_s) {
            const QString interface = message.arguments().value(0).toString();
            ++getAllCount[message.path()];
            if (!properties.contains(message.path()) || !properties[message.path()].contains(interface)) {
                connection.send(message.createErrorReply(QDBusError::UnknownObject, u"no such object"_s));
                return true;
            }
            connection.send(message.createReply(QVariant::fromValue(properties[message.path()][interface])));
            return true;
        }
        if (message.member() == u"GetManagedObjects"_s) {
            ++managedCount;
            connection.send(message.createReply(QVariant::fromValue(objects)));
            return true;
        }
        if (message.member() == u"Set"_s) {
            const QString interface = message.arguments().value(0).toString();
            const QString name = message.arguments().value(1).toString();
            const QVariant value = message.arguments().value(2).value<QDBusVariant>().variant();
            calls << u"Set %1 %2=%3"_s.arg(message.path(), name, value.toString());
            if (properties.contains(message.path())) {
                properties[message.path()][interface][name] = value;
            }
            for (auto it = objects.begin(); it != objects.end(); ++it) {
                if (it.key().path() == message.path() && it.value().contains(interface)) {
                    it.value()[interface][name] = value;
                }
            }
            connection.send(message.createReply());
            return true;
        }
        if (message.member() == u"ListConnections"_s) {
            QList<QDBusObjectPath> list;
            for (const QString &p : connectionSettings.keys()) {
                list << QDBusObjectPath(p);
            }
            connection.send(message.createReply(QVariant::fromValue(list)));
            return true;
        }
        if (message.member() == u"GetSettings"_s) {
            connection.send(message.createReply(QVariant::fromValue(connectionSettings.value(message.path()))));
            return true;
        }
        if (message.member() == u"ActivateConnection"_s) {
            calls << u"ActivateConnection %1 %2"_s.arg(qdbus_cast<QDBusObjectPath>(message.arguments().value(0)).path(),
                                                     qdbus_cast<QDBusObjectPath>(message.arguments().value(2)).path());
            connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(u"/active/9"_s))));
            return true;
        }
        if (message.member() == u"AddAndActivateConnection"_s) {
            const InterfaceMap settings = qdbus_cast<InterfaceMap>(message.arguments().value(0));
            calls << u"AddAndActivateConnection %1 %2"_s.arg(QString::fromUtf8(settings.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray()),
                                                           qdbus_cast<QDBusObjectPath>(message.arguments().value(2)).path());
            QDBusMessage r = message.createReply();
            r << QVariant::fromValue(QDBusObjectPath(u"/conn/new"_s)) << QVariant::fromValue(QDBusObjectPath(u"/active/10"_s));
            connection.send(r);
            return true;
        }
        if (message.member() == u"AddAndActivateConnection2"_s) {
            const InterfaceMap settings = qdbus_cast<InterfaceMap>(message.arguments().value(0));
            calls << u"AddAndActivateConnection2 %1 %2 %3 %4 %5"_s.arg(
                QString::fromUtf8(settings.value(u"802-11-wireless"_s).value(u"ssid"_s).toByteArray()),
                settings.value(u"802-11-wireless"_s).value(u"mode"_s).toString(), settings.value(u"ipv4"_s).value(u"method"_s).toString(),
                settings.value(u"802-11-wireless-security"_s).value(u"key-mgmt"_s).toString(),
                qdbus_cast<QVariantMap>(message.arguments().value(3)).value(u"persist"_s).toString());
            QDBusMessage r = message.createReply();
            r << QVariant::fromValue(QDBusObjectPath(u"/conn/spot"_s)) << QVariant::fromValue(QDBusObjectPath(u"/active/11"_s)) << QVariantMap();
            connection.send(r);
            return true;
        }
        if (message.member() == u"DeactivateConnection"_s) {
            calls << u"DeactivateConnection "_s + qdbus_cast<QDBusObjectPath>(message.arguments().value(0)).path();
            connection.send(message.createReply());
            return true;
        }
        if (message.member() == u"RequestScan"_s || message.member() == u"Connect"_s || message.member() == u"Disconnect"_s) {
            calls << message.member() + u' ' + message.path();
            connection.send(message.createReply());
            if (message.member() == u"RequestScan"_s && scanDone) {
                QTimer::singleShot(600, this, [this] {
                    QMutexLocker l(&lock);
                    scanDone();
                });
            }
            return true;
        }
        return false;
    }
};

class Service : public QObject
{
    Q_OBJECT
public:
    Service(const QString &name, const QString &root)
        : m_name(name)
        , m_root(root)
    {
    }
    StandIn standIn;
public Q_SLOTS:
    void start()
    {
        qDBusRegisterMetaType<InterfaceMap>();
        qDBusRegisterMetaType<ManagedObjects>();
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, m_name);
        bus.registerVirtualObject(m_root, &standIn, QDBusConnection::SubPath);
        bus.registerService(m_name);
    }
    void changed(const QString &path, const QString &interface)
    {
        QDBusMessage s = QDBusMessage::createSignal(path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
        s << interface << QVariantMap() << QStringList();
        QDBusConnection(m_name).send(s);
    }

    /// `count` PropertiesChanged signals back to back, each with the property
    /// `name` (if given) in the changed map.
    void burst(const QString &path, const QString &interface, const QString &name, int count)
    {
        for (int i = 0; i < count; ++i) {
            QDBusMessage s = QDBusMessage::createSignal(path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
            QVariantMap map;
            if (!name.isEmpty()) {
                map.insert(name, true);
            }
            s << interface << map << QStringList();
            QDBusConnection(m_name).send(s);
        }
    }

private:
    QString m_name;
    QString m_root;
};
} // namespace

class StatusSourcesTest : public QObject
{
    Q_OBJECT

private:
    // Runs `service` in its own thread.
    void run(Service *service, QThread *thread)
    {
        service->moveToThread(thread);
        service->standIn.moveToThread(thread); // its messages are handled there
        thread->start();
        QMetaObject::invokeMethod(service, "start", Qt::BlockingQueuedConnection);
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Airplane mode and the hotspot write plasma-nm's settings: a test
        // folder of their own, never the person's.
        QStandardPaths::setTestModeEnabled(true);
        KConfigGroup group(KSharedConfig::openConfig(u"plasma-nm"_s), u"General"_s);
        group.deleteGroup();
        group.config()->sync();
    }

    void missingServicesAreUnavailable()
    {
        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        BluetoothStatus bluetooth(nullptr, QDBusConnection::sessionBus());
        QVERIFY(!network.available());
        QVERIFY(!network.offline()); // unknown is not offline
        QVERIFY(!bluetooth.available());
    }

    // LW-16: the list waits for the scan it asks for. Right after
    // RequestScan NetworkManager still lists what it saw before (while
    // connected, often the connected network alone); LastScan changes when
    // the scan is done.
    void wifiListWaitsForTheScan()
    {
        Service nm(u"org.freedesktop.NetworkManager"_s, nmPath);
        const QString device = nmPath + u"/Devices/3"_s;
        const QString ap1 = nmPath + u"/AccessPoint/1"_s, ap2 = nmPath + u"/AccessPoint/2"_s, ap3 = nmPath + u"/AccessPoint/3"_s;
        const QString apInterface = u"org.freedesktop.NetworkManager.AccessPoint"_s;
        const QString wireless = u"org.freedesktop.NetworkManager.Device.Wireless"_s;
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s] = {
                {u"WirelessEnabled"_s, true}, {u"State"_s, 70u},
                {u"Devices"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(device)})},
                {u"ActiveConnections"_s, QVariant::fromValue(QList<QDBusObjectPath>{})}};
            nm.standIn.properties[device][u"org.freedesktop.NetworkManager.Device"_s] = {{u"DeviceType"_s, 2u}};
            nm.standIn.properties[device][wireless] = {
                {u"AccessPoints"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(ap2)})},
                {u"ActiveAccessPoint"_s, QVariant::fromValue(QDBusObjectPath(ap2))},
                {u"LastScan"_s, qint64(1000)}};
            nm.standIn.properties[ap1][apInterface] = {{u"Ssid"_s, QByteArray("Cafe")}, {u"Strength"_s, QVariant::fromValue(uchar(70))}, {u"WpaFlags"_s, 0u}, {u"RsnFlags"_s, 0u}, {u"Flags"_s, 0u}};
            nm.standIn.properties[ap2][apInterface] = {{u"Ssid"_s, QByteArray("Home")}, {u"Strength"_s, QVariant::fromValue(uchar(40))}, {u"WpaFlags"_s, 0u}, {u"RsnFlags"_s, 8u}, {u"Flags"_s, 1u}};
            nm.standIn.properties[ap3][apInterface] = {{u"Ssid"_s, QByteArray("Library")}, {u"Strength"_s, QVariant::fromValue(uchar(20))}, {u"WpaFlags"_s, 0u}, {u"RsnFlags"_s, 0u}, {u"Flags"_s, 0u}};
            nm.standIn.properties[nmPath + u"/Settings"_s][u"org.freedesktop.NetworkManager.Settings"_s] = {};
            nm.standIn.scanDone = [&nm, device, wireless, ap1, ap2, ap3] {
                QVariantMap &w = nm.standIn.properties[device][wireless];
                w[u"AccessPoints"_s] = QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(ap1), QDBusObjectPath(ap2), QDBusObjectPath(ap3)});
                w[u"LastScan"_s] = qint64(2000);
            };
        }
        QThread thread;
        run(&nm, &thread);

        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(network.available());
        network.scan();
        QVERIFY(network.scanning());
        QTRY_VERIFY_WITH_TIMEOUT(!network.scanning(), 8000);
        QStringList names;
        for (const QVariant &n : network.networks()) {
            names << n.toMap().value(u"ssid"_s).toString();
        }
        QCOMPARE(names, (QStringList{u"Home"_s, u"Cafe"_s, u"Library"_s})); // connected first, then by strength

        thread.quit();
        thread.wait();
    }

    void networkManager()
    {
        Service nm(u"org.freedesktop.NetworkManager"_s, nmPath);
        {
            QMutexLocker l(&nm.standIn.lock);
            const QString wifi = nmPath + u"/ActiveConnection/1"_s;
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s] = {
                {u"WirelessEnabled"_s, true},
                {u"WirelessHardwareEnabled"_s, true},
                {u"State"_s, 70u}, // connected (global)
                {u"ActiveConnections"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(wifi)})}};
            nm.standIn.properties[wifi][activeInterface] = {{u"Id"_s, u"Home"_s}, {u"Type"_s, u"802-11-wireless"_s}, {u"Vpn"_s, false}};
        }
        QThread thread;
        run(&nm, &thread);

        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(network.available());
        QVERIFY(network.wifiEnabled());
        QCOMPARE(network.wifiName(), u"Home"_s);
        QVERIFY(!network.offline());
        QVERIFY(!network.vpn());

        // A WireGuard connection comes up: in use (rule 4.12).
        QSignalSpy changed(&network, &NetworkStatus::changed);
        {
            QMutexLocker l(&nm.standIn.lock);
            const QString wg = nmPath + u"/ActiveConnection/2"_s;
            auto &p = nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s];
            p[u"ActiveConnections"_s] = QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(nmPath + u"/ActiveConnection/1"_s), QDBusObjectPath(wg)});
            nm.standIn.properties[wg][activeInterface] = {{u"Id"_s, u"Office"_s}, {u"Type"_s, u"wireguard"_s}, {u"Vpn"_s, false}};
        }
        QMetaObject::invokeMethod(&nm, "changed", Q_ARG(QString, nmPath), Q_ARG(QString, u"org.freedesktop.NetworkManager"_s));
        QTRY_VERIFY(network.vpn());
        QCOMPARE(network.vpnName(), u"Office"_s);

        // Wi-Fi switched off, nothing connected: offline.
        {
            QMutexLocker l(&nm.standIn.lock);
            auto &p = nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s];
            p[u"WirelessEnabled"_s] = false;
            p[u"State"_s] = 20u; // disconnected
            p[u"ActiveConnections"_s] = QVariant::fromValue(QList<QDBusObjectPath>{});
        }
        QMetaObject::invokeMethod(&nm, "changed", Q_ARG(QString, nmPath), Q_ARG(QString, u"org.freedesktop.NetworkManager"_s));
        QTRY_VERIFY(network.offline());
        QVERIFY(!network.wifiEnabled());
        QCOMPARE(network.wifiName(), QString());
        QVERIFY(!network.vpn());

        thread.quit();
        thread.wait();
    }

    // The strength of the connected network, for the clock's picture of it:
    // read once, then followed by its own signals, with no read per signal.
    void wifiStrengthIsFollowed()
    {
        Service nm(u"org.freedesktop.NetworkManager"_s, nmPath);
        const QString device = nmPath + u"/Devices/3"_s, ap1 = nmPath + u"/AccessPoint/1"_s, ap2 = nmPath + u"/AccessPoint/2"_s;
        const QString apInterface = u"org.freedesktop.NetworkManager.AccessPoint"_s;
        const QString wireless = u"org.freedesktop.NetworkManager.Device.Wireless"_s;
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s] = {
                {u"WirelessEnabled"_s, true}, {u"State"_s, 70u},
                {u"Devices"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(device)})},
                {u"ActiveConnections"_s, QVariant::fromValue(QList<QDBusObjectPath>{})}};
            nm.standIn.properties[device][u"org.freedesktop.NetworkManager.Device"_s] = {{u"DeviceType"_s, 2u}};
            nm.standIn.properties[device][wireless] = {{u"ActiveAccessPoint"_s, QVariant::fromValue(QDBusObjectPath(ap1))}};
            nm.standIn.properties[ap1][apInterface] = {{u"Strength"_s, QVariant::fromValue(uchar(80))}};
            nm.standIn.properties[ap2][apInterface] = {{u"Strength"_s, QVariant::fromValue(uchar(30))}};
        }
        QThread thread;
        run(&nm, &thread);
        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        QTRY_COMPARE(network.wifiStrength(), 80);

        // Weaker: the signal's own value, and nothing is read again.
        int reads = 0;
        {
            QMutexLocker l(&nm.standIn.lock);
            reads = nm.standIn.getAllCount[nmPath];
        }
        QSignalSpy others(&network, &NetworkStatus::changed);
        const auto signal = [&nm](const QString &path, const QString &interface, const QVariantMap &values) {
            QMetaObject::invokeMethod(&nm, [=] {
                QDBusMessage s = QDBusMessage::createSignal(path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
                s << interface << values << QStringList();
                QDBusConnection(u"org.freedesktop.NetworkManager"_s).send(s);
            });
        };
        signal(ap2, apInterface, {{u"Strength"_s, QVariant::fromValue(uchar(10))}}); // another one's: not ours
        signal(ap1, apInterface, {{u"Strength"_s, QVariant::fromValue(uchar(44))}});
        QTRY_COMPARE(network.wifiStrength(), 44);
        QTest::qWait(400); // past the debounce
        {
            QMutexLocker l(&nm.standIn.lock);
            QCOMPARE(nm.standIn.getAllCount[nmPath], reads);
        }
        QCOMPARE(others.count(), 0);

        // Roamed to another access point.
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[device][wireless][u"ActiveAccessPoint"_s] = QVariant::fromValue(QDBusObjectPath(ap2));
        }
        signal(device, wireless, {{u"ActiveAccessPoint"_s, QVariant::fromValue(QDBusObjectPath(ap2))}});
        QTRY_COMPARE(network.wifiStrength(), 30);

        // Disconnected: unknown.
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[device][wireless][u"ActiveAccessPoint"_s] = QVariant::fromValue(QDBusObjectPath(u"/"_s));
        }
        signal(device, wireless, {{u"ActiveAccessPoint"_s, QVariant::fromValue(QDBusObjectPath(u"/"_s))}});
        QTRY_COMPARE(network.wifiStrength(), -1);

        thread.quit();
        thread.wait();
    }

    // Maintainer decision 31: Wi-Fi's list of networks and its switch, and
    // connecting to a saved or a new network.
    void wifiNetworksAndConnect()
    {
        Service nm(u"org.freedesktop.NetworkManager"_s, nmPath);
        const QString device = nmPath + u"/Devices/3"_s;
        const QString ap1 = nmPath + u"/AccessPoint/1"_s, ap2 = nmPath + u"/AccessPoint/2"_s, ap3 = nmPath + u"/AccessPoint/3"_s;
        const QString apInterface = u"org.freedesktop.NetworkManager.AccessPoint"_s;
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s] = {
                {u"WirelessEnabled"_s, true}, {u"State"_s, 70u},
                {u"Devices"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(device)})},
                {u"ActiveConnections"_s, QVariant::fromValue(QList<QDBusObjectPath>{})}};
            nm.standIn.properties[device][u"org.freedesktop.NetworkManager.Device"_s] = {{u"DeviceType"_s, 2u}};
            nm.standIn.properties[device][u"org.freedesktop.NetworkManager.Device.Wireless"_s] = {
                {u"AccessPoints"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(ap1), QDBusObjectPath(ap2), QDBusObjectPath(ap3)})},
                {u"ActiveAccessPoint"_s, QVariant::fromValue(QDBusObjectPath(ap2))}};
            nm.standIn.properties[ap1][apInterface] = {{u"Ssid"_s, QByteArray("Cafe")}, {u"Strength"_s, QVariant::fromValue(uchar(70))}, {u"WpaFlags"_s, 0u}, {u"RsnFlags"_s, 0u}, {u"Flags"_s, 0u}};
            nm.standIn.properties[ap2][apInterface] = {{u"Ssid"_s, QByteArray("Home")}, {u"Strength"_s, QVariant::fromValue(uchar(40))}, {u"WpaFlags"_s, 0u}, {u"RsnFlags"_s, 8u}, {u"Flags"_s, 1u}};
            nm.standIn.properties[ap3][apInterface] = {{u"Ssid"_s, QByteArray("Cafe")}, {u"Strength"_s, QVariant::fromValue(uchar(20))}, {u"WpaFlags"_s, 0u}, {u"RsnFlags"_s, 0u}, {u"Flags"_s, 0u}};
            nm.standIn.properties[nmPath + u"/Settings"_s][u"org.freedesktop.NetworkManager.Settings"_s] = {};
            InterfaceMap home;
            home[u"802-11-wireless"_s] = QVariantMap{{u"ssid"_s, QByteArray("Home")}};
            nm.standIn.connectionSettings[nmPath + u"/Settings/5"_s] = home;
        }
        QThread thread;
        run(&nm, &thread);

        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(network.available());
        QVERIFY(network.hasWifi());
        // Read off the GUI thread (open point 46): empty while scanning.
        QSignalSpy networksChanged(&network, &NetworkStatus::networksChanged);
        network.scan();
        QVERIFY(network.scanning());
        QVERIFY(network.networks().isEmpty());
        QTRY_VERIFY(!network.scanning());
        const QVariantList list = network.networks();
        QCOMPARE(list.size(), 2); // one per name
        QCOMPARE(list.at(0).toMap().value(u"ssid"_s).toString(), u"Home"_s); // connected first
        QVERIFY(list.at(0).toMap().value(u"active"_s).toBool());
        QVERIFY(list.at(0).toMap().value(u"known"_s).toBool());
        QVERIFY(list.at(0).toMap().value(u"secured"_s).toBool());
        QCOMPARE(list.at(1).toMap().value(u"ssid"_s).toString(), u"Cafe"_s);
        QCOMPARE(list.at(1).toMap().value(u"strength"_s).toInt(), 70); // the strongest of the two
        QVERIFY(!list.at(1).toMap().value(u"known"_s).toBool());
        QTRY_VERIFY(nm.standIn.calls.contains(u"RequestScan "_s + device));
        // A new scan never shows the older list meanwhile (decision 46).
        network.scan();
        QVERIFY(network.networks().isEmpty());
        QTRY_COMPARE(network.networks().size(), 2);
        QCOMPARE(networksChanged.count(), 4);

        network.connectTo(u"Home"_s); // saved: its connection
        QTRY_VERIFY(nm.standIn.calls.contains(u"ActivateConnection "_s + nmPath + u"/Settings/5 "_s + ap2));
        network.connectTo(u"Cafe"_s); // new: added, on the strongest access point
        QTRY_VERIFY(nm.standIn.calls.contains(u"AddAndActivateConnection Cafe "_s + ap1));

        network.setWifiEnabled(false);
        QTRY_VERIFY(nm.standIn.calls.contains(u"Set "_s + nmPath + u" WirelessEnabled=false"_s));
        QTRY_VERIFY(!network.wifiEnabled());

        thread.quit();
        thread.wait();
    }

    // TP-10: one match per service; paths that came and went are not kept, and
    // a storm of change signals is read once per 200 ms, not once per signal.
    void networkManagerChurn()
    {
        Service nm(u"org.freedesktop.NetworkManager"_s, nmPath);
        const auto activate = [&nm](int round, int count) {
            QList<QDBusObjectPath> list;
            QMutexLocker l(&nm.standIn.lock);
            for (int i = 0; i < count; ++i) {
                const QString path = nmPath + u"/ActiveConnection/%1"_s.arg(round * 1000 + i);
                list << QDBusObjectPath(path);
                nm.standIn.properties[path][activeInterface] = {{u"Id"_s, u"c"_s}, {u"Type"_s, u"ethernet"_s}, {u"Vpn"_s, false}};
            }
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s] = {
                {u"WirelessEnabled"_s, true}, {u"State"_s, 70u}, {u"ActiveConnections"_s, QVariant::fromValue(list)}};
        };
        activate(0, 1);
        QThread thread;
        run(&nm, &thread);
        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(network.available());
        QTRY_COMPARE(network.watchedCount(), 2); // NetworkManager and its one connection

        // 1000 connection paths over the rounds, 25 active at a time.
        for (int round = 1; round <= 40; ++round) {
            activate(round, 25);
            QMetaObject::invokeMethod(&nm, "changed", Qt::BlockingQueuedConnection, Q_ARG(QString, nmPath), Q_ARG(QString, u"org.freedesktop.NetworkManager"_s));
            QTRY_COMPARE_WITH_TIMEOUT(network.watchedCount(), 26, 3000);
            QVERIFY(network.watchedCount() <= 26);
        }

        // 100 signals in a burst: a few reads, not 100.
        QTest::qWait(400);
        int before;
        {
            QMutexLocker l(&nm.standIn.lock);
            before = nm.standIn.getAllCount.value(nmPath);
        }
        QMetaObject::invokeMethod(&nm, "burst", Qt::BlockingQueuedConnection, Q_ARG(QString, nmPath), Q_ARG(QString, u"org.freedesktop.NetworkManager"_s),
                                  Q_ARG(QString, u"State"_s), Q_ARG(int, 100));
        QTest::qWait(800);
        {
            QMutexLocker l(&nm.standIn.lock);
            const int reads = nm.standIn.getAllCount.value(nmPath) - before;
            QVERIFY2(reads >= 1 && reads <= 4, qPrintable(u"reads: %1"_s.arg(reads)));
        }
        // Signals from paths that are not watched read nothing.
        {
            QMutexLocker l(&nm.standIn.lock);
            before = nm.standIn.getAllCount.value(nmPath);
        }
        QMetaObject::invokeMethod(&nm, "burst", Qt::BlockingQueuedConnection, Q_ARG(QString, nmPath + u"/ActiveConnection/gone"_s),
                                  Q_ARG(QString, activeInterface), Q_ARG(QString, u"State"_s), Q_ARG(int, 50));
        QTest::qWait(600);
        {
            QMutexLocker l(&nm.standIn.lock);
            QCOMPARE(nm.standIn.getAllCount.value(nmPath), before);
        }

        thread.quit();
        thread.wait();
    }

    // TP-10: devices seen during discovery are not watched, and their signal
    // strength changes read nothing.
    void blueZDiscovery()
    {
        Service bluez(u"org.bluez"_s, u"/"_s);
        const QString adapter = u"/org/bluez/hci0"_s;
        const QString paired = u"/org/bluez/hci0/dev_paired"_s;
        {
            QMutexLocker l(&bluez.standIn.lock);
            bluez.standIn.objects[QDBusObjectPath(adapter)][u"org.bluez.Adapter1"_s] = {{u"Powered"_s, true}};
            bluez.standIn.objects[QDBusObjectPath(paired)][u"org.bluez.Device1"_s] = {{u"Alias"_s, u"Keys"_s}, {u"Paired"_s, true}, {u"Connected"_s, false}};
            for (int i = 0; i < 200; ++i) {
                bluez.standIn.objects[QDBusObjectPath(u"/org/bluez/hci0/dev_ble_%1"_s.arg(i))][u"org.bluez.Device1"_s] = {{u"Alias"_s, u"ble"_s}, {u"Paired"_s, false}};
            }
        }
        QThread thread;
        run(&bluez, &thread);
        BluetoothStatus bluetooth(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(bluetooth.available());
        QCOMPARE(bluetooth.watchedCount(), 2); // the adapter and the paired device
        QCOMPARE(bluetooth.devices().size(), 1);

        const auto reads = [&bluez] {
            QMutexLocker l(&bluez.standIn.lock);
            return bluez.standIn.managedCount;
        };
        QTest::qWait(400);
        int before = reads();
        for (int i = 0; i < 200; ++i) {
            QMetaObject::invokeMethod(&bluez, "burst", Qt::BlockingQueuedConnection, Q_ARG(QString, u"/org/bluez/hci0/dev_ble_%1"_s.arg(i)),
                                      Q_ARG(QString, u"org.bluez.Device1"_s), Q_ARG(QString, u"RSSI"_s), Q_ARG(int, 1));
        }
        QTest::qWait(600);
        QCOMPARE(reads(), before); // a storm of discovery noise: no read

        // A paired device changing in a burst: debounced.
        QMetaObject::invokeMethod(&bluez, "burst", Qt::BlockingQueuedConnection, Q_ARG(QString, paired), Q_ARG(QString, u"org.bluez.Device1"_s),
                                  Q_ARG(QString, u"Connected"_s), Q_ARG(int, 100));
        QTest::qWait(800);
        const int after = reads() - before;
        QVERIFY2(after >= 1 && after <= 4, qPrintable(u"reads: %1"_s.arg(after)));

        thread.quit();
        thread.wait();
    }

    void blueZ()
    {
        Service bluez(u"org.bluez"_s, u"/"_s);
        const QString adapter = u"/org/bluez/hci0"_s;
        const QString headset = u"/org/bluez/hci0/dev_00_11_22_33_44_55"_s;
        {
            QMutexLocker l(&bluez.standIn.lock);
            bluez.standIn.objects[QDBusObjectPath(adapter)][u"org.bluez.Adapter1"_s] = {{u"Powered"_s, true}};
            bluez.standIn.objects[QDBusObjectPath(headset)][u"org.bluez.Device1"_s] = {{u"Alias"_s, u"Headset"_s}, {u"Connected"_s, true}};
            bluez.standIn.objects[QDBusObjectPath(u"/org/bluez/hci0/dev_66"_s)][u"org.bluez.Device1"_s] = {{u"Alias"_s, u"Mouse"_s}, {u"Connected"_s, false}};
        }
        QThread thread;
        run(&bluez, &thread);

        BluetoothStatus bluetooth(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(bluetooth.available());
        QVERIFY(bluetooth.powered());
        QCOMPARE(bluetooth.connected(), QStringList{u"Headset"_s});

        // Switched off: the adapter reports it.
        {
            QMutexLocker l(&bluez.standIn.lock);
            bluez.standIn.objects[QDBusObjectPath(adapter)][u"org.bluez.Adapter1"_s][u"Powered"_s] = false;
            bluez.standIn.objects[QDBusObjectPath(headset)][u"org.bluez.Device1"_s][u"Connected"_s] = false;
        }
        QMetaObject::invokeMethod(&bluez, "changed", Q_ARG(QString, adapter), Q_ARG(QString, u"org.bluez.Adapter1"_s));
        QTRY_VERIFY(!bluetooth.powered());
        QVERIFY(bluetooth.connected().isEmpty());

        // Decision 31: the switch and the paired devices.
        {
            QMutexLocker l(&bluez.standIn.lock);
            bluez.standIn.objects[QDBusObjectPath(headset)][u"org.bluez.Device1"_s][u"Paired"_s] = true;
        }
        QMetaObject::invokeMethod(&bluez, "burst", Qt::BlockingQueuedConnection, Q_ARG(QString, headset), Q_ARG(QString, u"org.bluez.Device1"_s),
                                  Q_ARG(QString, u"Paired"_s), Q_ARG(int, 1));
        QTRY_COMPARE(bluetooth.devices().size(), 1);
        QCOMPARE(bluetooth.devices().first().toMap().value(u"name"_s).toString(), u"Headset"_s);
        bluetooth.setPowered(true);
        QTRY_VERIFY(bluetooth.powered());
        bluetooth.toggleDevice(headset); // not connected: connect
        QTRY_VERIFY(bluez.standIn.calls.contains(u"Connect "_s + headset));

        thread.quit();
        thread.wait();
    }

    // Missing tools 6 to 8 (the maintainer approved, 2026-12-22): the
    // hotspot as Plasma makes it, kept out of the Wi-Fi name; the saved VPNs
    // and activating one; airplane mode turning the radios off and back, with
    // plasma-nm's flag.
    void hotspotVpnsAndAirplane()
    {
        Service nm(u"org.freedesktop.NetworkManager"_s, nmPath);
        Service bluez(u"org.bluez"_s, u"/"_s);
        const QString device = nmPath + u"/Devices/3"_s;
        const QString spot = nmPath + u"/ActiveConnection/7"_s;
        KConfigGroup group(KSharedConfig::openConfig(u"plasma-nm"_s), u"General"_s);
        group.writeEntry("HotspotName", u"Desk-hotspot"_s);
        group.config()->sync();
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s] = {
                {u"WirelessEnabled"_s, true}, {u"WwanEnabled"_s, true}, {u"State"_s, 70u},
                {u"Devices"_s, QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(device)})},
                {u"ActiveConnections"_s, QVariant::fromValue(QList<QDBusObjectPath>{})}};
            nm.standIn.properties[device][u"org.freedesktop.NetworkManager.Device"_s] = {{u"DeviceType"_s, 2u}};
            nm.standIn.properties[device][u"org.freedesktop.NetworkManager.Device.Wireless"_s] = {
                {u"AccessPoints"_s, QVariant::fromValue(QList<QDBusObjectPath>{})}};
            nm.standIn.properties[spot][activeInterface] = {{u"Type"_s, u"802-11-wireless"_s}, {u"Id"_s, u"Desk-hotspot"_s}};
            InterfaceMap work, wg, home;
            work[u"connection"_s] = QVariantMap{{u"id"_s, u"Work"_s}, {u"type"_s, u"vpn"_s}};
            wg[u"connection"_s] = QVariantMap{{u"id"_s, u"Tunnel"_s}, {u"type"_s, u"wireguard"_s}};
            home[u"connection"_s] = QVariantMap{{u"id"_s, u"Home"_s}, {u"type"_s, u"802-11-wireless"_s}};
            nm.standIn.connectionSettings[nmPath + u"/Settings/1"_s] = work;
            nm.standIn.connectionSettings[nmPath + u"/Settings/2"_s] = wg;
            nm.standIn.connectionSettings[nmPath + u"/Settings/3"_s] = home;
        }
        {
            QMutexLocker l(&bluez.standIn.lock);
            bluez.standIn.objects[QDBusObjectPath(u"/org/bluez/hci0"_s)][u"org.bluez.Adapter1"_s] = {{u"Powered"_s, true}};
        }
        QThread nmThread, bluezThread;
        run(&nm, &nmThread);
        run(&bluez, &bluezThread);

        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        BluetoothStatus bluetooth(nullptr, QDBusConnection::sessionBus());
        HotspotBinding hotspot(&network);
        AirplaneBinding airplane(&network, &bluetooth);
        QTRY_VERIFY(network.available() && bluetooth.available());
        QVERIFY(hotspot.available());
        QVERIFY(!hotspot.isOn());
        QVERIFY(network.wwanEnabled());

        // The hotspot, as plasma-nm makes it, with a password made and kept.
        hotspot.requestSwitch(true);
        QTRY_VERIFY(nm.standIn.calls.contains(u"AddAndActivateConnection2 Desk-hotspot ap shared wpa-psk volatile"_s));
        group.config()->reparseConfiguration();
        QCOMPARE(group.readEntry("HotspotPassword", QString()).size(), 26);
        // Up: on, and not taken for the network joined.
        {
            QMutexLocker l(&nm.standIn.lock);
            nm.standIn.properties[nmPath][u"org.freedesktop.NetworkManager"_s][u"ActiveConnections"_s] =
                QVariant::fromValue(QList<QDBusObjectPath>{QDBusObjectPath(spot)});
        }
        QMetaObject::invokeMethod(&nm, "changed", Q_ARG(QString, nmPath), Q_ARG(QString, u"org.freedesktop.NetworkManager"_s));
        QTRY_VERIFY(network.hotspot());
        QVERIFY(hotspot.isOn());
        QCOMPARE(network.wifiName(), QString());
        hotspot.requestSwitch(false);
        QTRY_VERIFY(nm.standIn.calls.contains(u"DeactivateConnection "_s + spot));

        // The saved VPNs; WireGuard counts; Wi-Fi does not.
        network.readVpns();
        QTRY_COMPARE(network.vpnConnections().size(), 2);
        QCOMPARE(network.vpnConnections().at(0).toMap().value(u"name"_s).toString(), u"Work"_s);
        QCOMPARE(network.vpnConnections().at(1).toMap().value(u"name"_s).toString(), u"Tunnel"_s);
        network.activate(nmPath + u"/Settings/2"_s);
        QTRY_VERIFY(nm.standIn.calls.contains(u"ActivateConnection "_s + nmPath + u"/Settings/2 /"_s));

        // Airplane mode: every radio off, plasma-nm's flag on; off again:
        // what was on comes back.
        QVERIFY(!airplane.isOn());
        airplane.requestSwitch(true);
        QTRY_VERIFY(nm.standIn.calls.contains(u"Set "_s + nmPath + u" WirelessEnabled=false"_s));
        QTRY_VERIFY(nm.standIn.calls.contains(u"Set "_s + nmPath + u" WwanEnabled=false"_s));
        QTRY_VERIFY(!bluetooth.powered());
        QVERIFY(airplane.isOn());
        group.config()->reparseConfiguration();
        QVERIFY(group.readEntry("AirplaneModeEnabled", false));
        airplane.requestSwitch(false);
        QTRY_VERIFY(nm.standIn.calls.contains(u"Set "_s + nmPath + u" WirelessEnabled=true"_s));
        QTRY_VERIFY(nm.standIn.calls.contains(u"Set "_s + nmPath + u" WwanEnabled=true"_s));
        QTRY_VERIFY(bluetooth.powered());
        QVERIFY(!airplane.isOn());

        nmThread.quit();
        nmThread.wait();
        bluezThread.quit();
        bluezThread.wait();
    }
};

QTEST_GUILESS_MAIN(StatusSourcesTest)
#include "statussources_test.moc"
