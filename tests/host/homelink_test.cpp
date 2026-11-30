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
