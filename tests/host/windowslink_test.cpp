// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// WindowsLink (windowslink.h) against stand-in org.ticktock.Windows services
// on a private session bus (run under dbus-run-session): with no service,
// with tick-tock-windows' interface as merged (tick-tock-windows#3), with
// another ShowOverview signature, and with the service going away.

#include "windowslink.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
// tick-tock-windows as merged: ShowOverview(s source) and OverviewOpen.
class Windows : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Windows")
    Q_PROPERTY(bool OverviewOpen READ overviewOpen)
    Q_PROPERTY(QString OverviewSource READ overviewSource)
public:
    bool open = false;
    QString source;
    QString connection;
    /// As tick-tock-windows#4: OverviewOpen changes are announced.
    void setOpen(bool on)
    {
        open = on;
        QDBusMessage m = QDBusMessage::createSignal(u"/Windows"_s, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
        m << u"org.ticktock.Windows"_s << QVariantMap{{u"OverviewOpen"_s, on}} << QStringList();
        QDBusConnection(connection).send(m);
    }
    bool overviewOpen() const
    {
        return open;
    }
    QString overviewSource() const
    {
        return source;
    }
public Q_SLOTS:
    void ShowOverview(const QString &from)
    {
        source = from;
        setOpen(true);
    }
};

// An older or different interface: ShowOverview without a source.
class OtherWindows : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Windows")
    Q_PROPERTY(bool OverviewOpen READ overviewOpen)
public:
    bool overviewOpen() const
    {
        return false;
    }
public Q_SLOTS:
    void ShowOverview()
    {
    }
};

void serve(const QString &connection, QObject *object)
{
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection);
    bus.registerObject(u"/Windows"_s, object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
    bus.registerService(u"org.ticktock.Windows"_s);
}

void stop(const QString &connection)
{
    QDBusConnection bus(connection);
    bus.unregisterService(u"org.ticktock.Windows"_s);
    bus.unregisterObject(u"/Windows"_s);
    QDBusConnection::disconnectFromBus(connection);
}
} // namespace

class WindowsLinkTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void noWindowsNoOverview()
    {
        WindowsLink link(nullptr, QDBusConnection::sessionBus());
        QTest::qWait(200);
        QVERIFY(!link.available());
        QVERIFY(!link.overviewOpen());
        QVERIFY(!link.showOverview(u"timepiece"_s));
    }

    void opensTheOverviewAndLights()
    {
        Windows windows;
        windows.connection = u"windows"_s;
        serve(u"windows"_s, &windows);
        WindowsLink link(nullptr, QDBusConnection::sessionBus());
        QTRY_VERIFY(link.available());
        QVERIFY(!link.overviewOpen());
        QVERIFY(link.showOverview(u"timepiece"_s));
        QTRY_COMPARE(windows.source, u"timepiece"_s);
        // OverviewOpen is followed through PropertiesChanged.
        QTRY_VERIFY(link.overviewOpen());
        windows.setOpen(false);
        QTRY_VERIFY(!link.overviewOpen());
        // tick-tock-windows goes away: dimmed again.
        stop(u"windows"_s);
        QTRY_VERIFY(!link.available());
        QVERIFY(!link.showOverview(u"timepiece"_s));
        // And comes back.
        windows.connection = u"windows2"_s;
        serve(u"windows2"_s, &windows);
        QTRY_VERIFY(link.available());
        stop(u"windows2"_s);
    }

    void anotherSignatureIsNotUsed()
    {
        OtherWindows windows;
        serve(u"other"_s, &windows);
        WindowsLink link(nullptr, QDBusConnection::sessionBus());
        QTest::qWait(300);
        QVERIFY(!link.available());
        stop(u"other"_s);
    }
};

QTEST_GUILESS_MAIN(WindowsLinkTest)
#include "windowslink_test.moc"
