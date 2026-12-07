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
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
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
    // TP-03: an app's IconThemePath is searched in a bounded walk, so a
    // folder like /usr does not freeze the GUI thread; a theme laid out the
    // usual way is still found, .svg first, else the largest picture.
    void appIconIsBoundedAndFound()
    {
        QElapsedTimer t;
        t.start();
        QVERIFY(TrayHost::appIcon(u"/usr"_s, u"no-such-icon-tp03"_s).isNull());
        const qint64 first = t.elapsed();
        qDebug() << "an unknown name under /usr:" << first << "ms";
        QVERIFY2(first < 500, qPrintable(QString::number(first)));
        t.restart();
        QVERIFY(TrayHost::appIcon(u"/usr"_s, u"no-such-icon-tp03"_s).isNull());
        QVERIFY2(t.elapsed() < 20, qPrintable(QString::number(t.elapsed()))); // the miss is kept

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto png = [&](const QString &rel, int size) {
            QVERIFY(QDir(dir.path()).mkpath(QFileInfo(rel).path()));
            QImage image(size, size, QImage::Format_ARGB32);
            image.fill(Qt::red);
            QVERIFY(image.save(dir.filePath(rel)));
        };
        png(u"hicolor/16x16/apps/app.png"_s, 16);
        png(u"hicolor/32x32/apps/app.png"_s, 32);
        png(u"hicolor/22x22/apps/other.png"_s, 22);
        QCOMPARE(TrayHost::appIcon(dir.path(), u"app"_s).size(), QSize(32, 32));
        // The app writes its new icon over the same file: read again.
        png(u"hicolor/32x32/apps/app.png"_s, 48);
        QCOMPARE(TrayHost::appIcon(dir.path(), u"app"_s).size(), QSize(48, 48));
        // Nothing outside its folder.
        QVERIFY(TrayHost::appIcon(dir.path(), u"../app"_s).isNull());
        QVERIFY(TrayHost::appIcon(QString(), u"app"_s).isNull());
    }

    // LW-36: no icon theme name for a made-up app.
    void noThemeIconForAnUnknownApp()
    {
        QCOMPARE(TrayHost::themeIconFor(u"No Such App TP"_s, u"no-such-app-tp"_s), QString());
        QCOMPARE(TrayHost::themeIconFor(u"../etc"_s, QString()), QString());
    }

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
