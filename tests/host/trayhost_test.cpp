// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// TrayHost with someone else's StatusNotifierWatcher (kded in a Plasma
// session), on a private session bus (run under dbus-run-session): the items
// already registered are read without blocking The Timepiece's start, and
// one that registers later arrives by the watcher's signal.

#include "trayhost.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
class Watcher : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ items)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ hostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)
public:
    QStringList registered;
    QStringList hosts;
    QStringList items() const
    {
        return registered;
    }
    bool hostRegistered() const
    {
        return !hosts.isEmpty();
    }
    int protocolVersion() const
    {
        return 0;
    }
public Q_SLOTS:
    void RegisterStatusNotifierHost(const QString &service)
    {
        hosts << service;
    }
    void RegisterStatusNotifierItem(const QString &service)
    {
        registered << service;
        Q_EMIT StatusNotifierItemRegistered(service);
    }
Q_SIGNALS:
    void StatusNotifierItemRegistered(const QString &item);
    void StatusNotifierItemUnregistered(const QString &item);
    void StatusNotifierHostRegistered();
};

QStringList ids(const TrayHost &host)
{
    QStringList out;
    for (const QVariant &v : host.items()) {
        out << v.toMap().value(u"id"_s).toString();
    }
    return out;
}
}

class TrayHostTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void readsTheWatchersItemsWithoutBlocking()
    {
        // The watcher on a connection of its own, as kded would be.
        QDBusConnection kded = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kded"_s);
        QVERIFY(kded.isConnected());
        Watcher watcher;
        watcher.registered << u"org.example.Early/StatusNotifierItem"_s;
        QVERIFY(kded.registerObject(u"/StatusNotifierWatcher"_s, &watcher, QDBusConnection::ExportAllContents));
        QVERIFY(kded.registerService(u"org.kde.StatusNotifierWatcher"_s));

        TrayHost host;
        QVERIFY(!host.ownWatcher());
        // Read without blocking: not there yet when the constructor returns.
        QVERIFY(ids(host).isEmpty());
        QTRY_COMPARE(ids(host), QStringList{u"org.example.Early/StatusNotifierItem"_s});
        QTRY_COMPARE(watcher.hosts.size(), 1);
        // A later item arrives by the signal, once.
        watcher.RegisterStatusNotifierItem(u"org.example.Late/StatusNotifierItem"_s);
        QTRY_COMPARE(ids(host).size(), 2);
        QVERIFY(ids(host).contains(u"org.example.Late/StatusNotifierItem"_s));
    }

    // tick-tock-pie-engine#35: while a pie is open, its process owns
    // org.ticktock.ActivePie. A tray menu read meanwhile does not open when
    // another program's pie opened since it was asked for; our own pies do
    // not count.
    void noticesAnotherProgramsPie()
    {
        const QString name = u"org.ticktock.ActivePie"_s;
        QDBusConnection own = QDBusConnection::sessionBus();
        ActivePieWatch watch(own);
        int mark = watch.mark();
        // Our own pie: not another program's.
        QVERIFY(own.registerService(name));
        QTest::qWait(200);
        QVERIFY(!watch.otherOpenedSince(mark));
        QVERIFY(own.unregisterService(name));
        // Another program's pie.
        QDBusConnection other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"other"_s);
        QVERIFY(other.isConnected());
        QVERIFY(other.registerService(name));
        QTRY_VERIFY(watch.otherOpenedSince(mark));
        // It closing is not an opening; a new mark starts clean.
        mark = watch.mark();
        QVERIFY(other.unregisterService(name));
        QTest::qWait(200);
        QVERIFY(!watch.otherOpenedSince(mark));
        QDBusConnection::disconnectFromBus(u"other"_s);
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    TrayHostTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "trayhost_test.moc"
