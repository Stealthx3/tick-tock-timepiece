// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// HomeLink (homelink.h) against stand-in org.ticktock.Home services on a
// private session bus (run under dbus-run-session): with no service, with the
// expected SummonAnchored(iiss), with another signature, and with a call that
// fails.

#include "homelink.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QSignalSpy>
#include <QTest>
#include <QThread>

using namespace Qt::StringLiterals;

namespace
{
class Home : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Home")
public:
    QString last;
    bool fail = false;
public Q_SLOTS:
    void SummonAnchored(int x, int y, const QString &anchor, const QString &screen)
    {
        if (fail) {
            sendErrorReply(QDBusError::UnknownMethod, u"gone"_s);
            return;
        }
        last = u"%1,%2 %3 %4"_s.arg(x).arg(y).arg(anchor, screen);
    }
};

// tick-tock-home as merged (tick-tock-home-search#6): SummonAnchored, Menu and Activate.
class FullHome : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Home")
public:
    QString activated;
public Q_SLOTS:
    void SummonAnchored(int x, int y, const QString &anchor, const QString &screen)
    {
        Q_UNUSED(x)
        Q_UNUSED(y)
        Q_UNUSED(screen)
        if (anchor == u"bottom"_s) { // home rejects what it does not know; here: a direction it cannot open
            sendErrorReply(QDBusError::InvalidArgs, u"unknown anchor"_s);
        }
    }
    QString Menu()
    {
        return u"{\"format\":\"org.ticktock.menu\",\"version\":2,\"menu\":{\"id\":\"home\",\"label\":\"Home\",\"items\":[]}}"_s;
    }
    bool Activate(const QString &path)
    {
        activated = path;
        return path == u"power/lock"_s;
    }
};

// tick-tock-home for a fan that shows the music control (HostMenu).
class MusicHome : public FullHome
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Home")
public:
    QString stayed;
public Q_SLOTS:
    QString HostMenu()
    {
        return u"{\"host\":true}"_s;
    }
    QString ActivateStaying(const QString &path)
    {
        stayed = path;
        if (path == u"gone"_s) {
            sendErrorReply(QDBusError::InvalidArgs, u"no such choice"_s);
        }
        return path == u"music"_s ? u"Elisa did not start"_s : QString();
    }
    void change()
    {
        QDBusMessage m = QDBusMessage::createSignal(u"/Home"_s, u"org.ticktock.Home"_s, u"MenuItemChanged"_s);
        m << u"music"_s << u"{}"_s;
        QDBusConnection(u"music"_s).send(m);
    }
};

// tick-tock-home with the keyed summon (tick-tock-home-search#16).
class KeyedHome : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Home")
public:
    QString last;
    QString plain;
public Q_SLOTS:
    void SummonAnchored(int x, int y, const QString &anchor, const QString &screen)
    {
        plain = u"%1,%2 %3 %4"_s.arg(x).arg(y).arg(anchor, screen);
    }
    void SummonAnchoredKeyed(int x, int y, const QString &anchor, const QString &screen, const QString &zoomKey)
    {
        last = u"%1,%2 %3 %4 %5"_s.arg(x).arg(y).arg(anchor, screen, zoomKey);
    }
};

class OldHome : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Home")
public Q_SLOTS:
    void SummonAnchored(int x, int y)
    {
        Q_UNUSED(x)
        Q_UNUSED(y)
    }
};

// Serves `object` as org.ticktock.Home on a connection of its own.
QDBusConnection serve(const QString &connection, QObject *object)
{
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection);
    bus.registerObject(u"/Home"_s, object, QDBusConnection::ExportAllSlots);
    bus.registerService(u"org.ticktock.Home"_s);
    return bus;
}
// Serves `object` from its own thread, so blocking calls (Menu) are answered.
class Server : public QObject
{
    Q_OBJECT
public:
    QObject *object = nullptr;
public Q_SLOTS:
    void start(const QString &connection)
    {
        serve(connection, object);
    }
};

void stop(const QString &connection)
{
    QDBusConnection bus(connection);
    bus.unregisterService(u"org.ticktock.Home"_s);
    bus.unregisterObject(u"/Home"_s);
    QDBusConnection::disconnectFromBus(connection);
}
} // namespace

class HomeLinkTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // tick-tock-home-search#16: when the keyed summon is offered it is used,
    // with the clock's home fan's own zoom key.
    void keyedSummonCarriesTheZoomKey()
    {
        KeyedHome home;
        serve(u"keyed"_s, &home);
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(link.available());
        link.setScreen(QPointF(100, 0), u"DP-1"_s);
        QVERIFY(link.summon(40, 700, u"top"_s));
        QTRY_COMPARE(home.last, u"140,700 top DP-1 timepiece/home"_s);
        QVERIFY(home.plain.isEmpty());
        stop(u"keyed"_s);
    }

    void noHomeNoSummon()
    {
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        QTest::qWait(200);
        QVERIFY(!link.available());
        QVERIFY(!link.summon(10, 10, u"bottom"_s));
    }

    void summonsWhenOffered()
    {
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        link.setScreen({100, 50}, u"Virtual-1"_s);
        Home home;
        serve(u"home"_s, &home);
        QTRY_VERIFY(link.available()); // found by introspection when the service appears
        QVERIFY(link.summon(640, 778, u"bottom"_s));
        QTRY_COMPARE(home.last, u"740,828 bottom Virtual-1"_s); // global coordinates

        // A call that fails: reported, and no longer offered.
        QSignalSpy failed(&link, &HomeLink::summonFailed);
        home.fail = true;
        QVERIFY(link.summon(1, 1, u"bottom"_s));
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!link.available());

        // The service goes away and comes back: checked again.
        stop(u"home"_s);
        home.fail = false;
        serve(u"home2"_s, &home);
        QTRY_VERIFY(link.available());
        stop(u"home2"_s);
        QTRY_VERIFY(!link.available());
    }

    // Integration decision 42: Menu and Activate, and InvalidArgs as a failed summon.
    void menuAndActivate()
    {
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        QVERIFY(!link.menuAvailable());
        QCOMPARE(link.menu(), QString());
        FullHome home;
        Server server;
        server.object = &home;
        QThread thread;
        home.moveToThread(&thread);
        server.moveToThread(&thread);
        thread.start();
        QMetaObject::invokeMethod(&server, "start", Qt::BlockingQueuedConnection, Q_ARG(QString, u"full"_s));
        QTRY_VERIFY(link.menuAvailable());
        QVERIFY(link.available());
        QVERIFY(link.menu().contains(u"org.ticktock.menu"_s));
        link.activate(u"power/lock"_s);
        QTRY_COMPARE(home.activated, u"power/lock"_s);

        QSignalSpy failed(&link, &HomeLink::summonFailed);
        QVERIFY(link.summon(1, 1, u"bottom"_s));
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(link.available()); // InvalidArgs: this call failed, the method is still there
        stop(u"full"_s);
        QTRY_VERIFY(!link.menuAvailable());
        thread.quit();
        thread.wait();
    }

    void aFanWithTheMusicControl()
    {
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        MusicHome home;
        Server server;
        server.object = &home;
        QThread thread;
        home.moveToThread(&thread);
        server.moveToThread(&thread);
        thread.start();
        QMetaObject::invokeMethod(&server, "start", Qt::BlockingQueuedConnection, Q_ARG(QString, u"music"_s));
        QTRY_VERIFY(link.menuAvailable() && link.hostMenuAvailable());
        // Until the fan can show it: the plain menu, its leaves run as before.
        QVERIFY(link.menu().contains(u"org.ticktock.menu"_s));
        link.activate(u"power/lock"_s);
        QTRY_COMPARE(home.activated, u"power/lock"_s);
        QVERIFY(home.stayed.isEmpty());
        link.setShowsMusic(true);
        QCOMPARE(link.menu(), u"{\"host\":true}"_s);
        // Every leaf of that menu is answered: worked, did not, not there.
        QSignalSpy ran(&link, &HomeLink::ran);
        link.activate(u"table"_s);
        QTRY_COMPARE(ran.size(), 1);
        QCOMPARE(ran.at(0), (QVariantList{u"table"_s, QString()}));
        link.activate(u"music"_s);
        QTRY_COMPARE(ran.size(), 2);
        QCOMPARE(ran.at(1), (QVariantList{u"music"_s, u"Elisa did not start"_s}));
        link.activate(u"gone"_s);
        QTRY_COMPARE(ran.size(), 3);
        QVERIFY(!ran.at(2).at(1).toString().isEmpty());
        QSignalSpy changed(&link, &HomeLink::itemChanged);
        QMetaObject::invokeMethod(&home, "change", Qt::QueuedConnection);
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(changed.at(0), (QVariantList{u"music"_s, u"{}"_s}));
        // Home goes while it is asked: answered all the same.
        stop(u"music"_s);
        link.activate(u"table"_s);
        QTRY_COMPARE(ran.size(), 4);
        QVERIFY(!ran.at(3).at(1).toString().isEmpty());
        QTRY_VERIFY(!link.hostMenuAvailable());
        thread.quit();
        thread.wait();
    }

    // A home that is there but busy as it starts (its event loop held for
    // longer than the Timepiece waits for its answer) is asked again: else
    // the clock kept the placeholder home pie until home started anew (an
    // e2e run on Arch, 2026-12-16).
    void aBusyHomeIsAskedAgain()
    {
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        FullHome home;
        Server server;
        server.object = &home;
        QThread thread;
        home.moveToThread(&thread);
        server.moveToThread(&thread);
        thread.start();
        QMetaObject::invokeMethod(&server, "start", Qt::BlockingQueuedConnection, Q_ARG(QString, u"busy"_s));
        QMetaObject::invokeMethod(&server, [] { QThread::msleep(1600); }); // busy right after it appeared
        QTest::qWait(1300);
        QVERIFY(!link.menuAvailable()); // it has not answered yet
        QTRY_VERIFY_WITH_TIMEOUT(link.menuAvailable(), 4000);
        QVERIFY(link.available());
        stop(u"busy"_s);
        QTRY_VERIFY(!link.menuAvailable());
        thread.quit();
        thread.wait();
    }

    void anotherSignatureCountsAsMissing()
    {
        OldHome old;
        serve(u"old"_s, &old);
        HomeLink link(nullptr, QDBusConnection::sessionBus());
        QTest::qWait(300);
        QVERIFY(!link.available());
        stop(u"old"_s);
    }
};

QTEST_GUILESS_MAIN(HomeLinkTest)
#include "homelink_test.moc"
