// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The status sources (statussources.h) against stand-in NetworkManager and
// BlueZ services on a private session bus (run under dbus-run-session). The
// stand-ins live on their own connection in their own thread, so the sources'
// blocking calls are answered.

#include "statussources.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVirtualObject>
#include <QMutex>
#include <QSignalSpy>
#include <QTest>
#include <QThread>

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
    QMap<QString, QMap<QString, QVariantMap>> properties; // path -> interface -> properties
    ManagedObjects objects;

    QString introspect(const QString &) const override
    {
        return {};
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        QMutexLocker l(&lock);
        if (message.member() == u"GetAll"_s) {
            const QString interface = message.arguments().value(0).toString();
            if (!properties.contains(message.path()) || !properties[message.path()].contains(interface)) {
                connection.send(message.createErrorReply(QDBusError::UnknownObject, u"no such object"_s));
                return true;
            }
            connection.send(message.createReply(QVariant::fromValue(properties[message.path()][interface])));
            return true;
        }
        if (message.member() == u"GetManagedObjects"_s) {
            connection.send(message.createReply(QVariant::fromValue(objects)));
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
    void missingServicesAreUnavailable()
    {
        NetworkStatus network(nullptr, QDBusConnection::sessionBus());
        BluetoothStatus bluetooth(nullptr, QDBusConnection::sessionBus());
        QVERIFY(!network.available());
        QVERIFY(!network.offline()); // unknown is not offline
        QVERIFY(!bluetooth.available());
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

        thread.quit();
        thread.wait();
    }
};

QTEST_GUILESS_MAIN(StatusSourcesTest)
#include "statussources_test.moc"
