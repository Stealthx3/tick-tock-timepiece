// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// TrayHost with someone else's StatusNotifierWatcher (kded in a Plasma
// session), on a private session bus (run under dbus-run-session): the items
// already registered are read without blocking The Timepiece's start, and
// one that registers later arrives by the watcher's signal. When the watcher
// restarts, the host registers again and reads its list again.

#include "dbusmenu.h"
#include "trayhost.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <memory>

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

/// A StatusNotifierWatcher on a connection of its own, as kded would be.
struct Kded {
    explicit Kded(const QString &connectionName)
        : name(connectionName)
        , bus(QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName))
    {
    }
    ~Kded()
    {
        stop();
        bus = QDBusConnection(QString());
        QDBusConnection::disconnectFromBus(name);
    }
    bool start()
    {
        return bus.isConnected() && bus.registerObject(u"/StatusNotifierWatcher"_s, &watcher, QDBusConnection::ExportAllContents)
            && bus.registerService(u"org.kde.StatusNotifierWatcher"_s);
    }
    void stop()
    {
        bus.unregisterService(u"org.kde.StatusNotifierWatcher"_s);
        bus.unregisterObject(u"/StatusNotifierWatcher"_s);
    }
    QString name;
    Watcher watcher;
    QDBusConnection bus;
};

/// A tray app: an item on a well-known name of its own bus connection. Its
/// Title is read on every GetAll, which counts how often the host asks.
class ItemApp : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
public:
    mutable int reads = 0;
    QString id() const
    {
        return u"app"_s;
    }
    QString title() const
    {
        ++reads;
        return u"App"_s;
    }
    QString status() const
    {
        return u"Active"_s;
    }
Q_SIGNALS:
    void NewTitle();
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
        Kded kded(u"kded"_s);
        kded.watcher.registered << u"org.example.Early/StatusNotifierItem"_s;
        QVERIFY(kded.start());

        TrayHost host;
        QVERIFY(!host.ownWatcher());
        // Read without blocking: not there yet when the constructor returns.
        QVERIFY(ids(host).isEmpty());
        QTRY_COMPARE(ids(host), QStringList{u"org.example.Early/StatusNotifierItem"_s});
        QTRY_COMPARE(kded.watcher.hosts.size(), 1);
        // A later item arrives by the signal, once.
        kded.watcher.RegisterStatusNotifierItem(u"org.example.Late/StatusNotifierItem"_s);
        QTRY_COMPARE(ids(host).size(), 2);
        QVERIFY(ids(host).contains(u"org.example.Late/StatusNotifierItem"_s));
    }

    // TP-11: kded restarts. The new watcher has never heard of this host or
    // its items: the host registers again and reads the new list (the items
    // that are gone leave, the new ones come).
    void followsAWatcherRestart()
    {
        auto first = std::make_unique<Kded>(u"kded1"_s);
        first->watcher.registered << u"org.example.One/StatusNotifierItem"_s << u"org.example.Two/StatusNotifierItem"_s;
        QVERIFY(first->start());

        TrayHost host;
        QVERIFY(!host.ownWatcher());
        QTRY_COMPARE(ids(host).size(), 2);
        QTRY_COMPARE(first->watcher.hosts.size(), 1);
        const QString hostName = first->watcher.hosts.first();

        // The watcher goes away and a new one takes the name on a new connection.
        first.reset();
        Kded second(u"kded2"_s);
        second.watcher.registered << u"org.example.Two/StatusNotifierItem"_s << u"org.example.Three/StatusNotifierItem"_s;
        QVERIFY(second.start());
        QTRY_COMPARE(second.watcher.hosts, QStringList{hostName});
        QTRY_COMPARE(ids(host).size(), 2);
        QVERIFY(!ids(host).contains(u"org.example.One/StatusNotifierItem"_s));
        QVERIFY(ids(host).contains(u"org.example.Two/StatusNotifierItem"_s));
        QVERIFY(ids(host).contains(u"org.example.Three/StatusNotifierItem"_s));
        // It still follows the new watcher's signals.
        second.watcher.RegisterStatusNotifierItem(u"org.example.Four/StatusNotifierItem"_s);
        QTRY_COMPARE(ids(host).size(), 3);
    }

    // TP-08: an item on a well-known name signals from its unique name; the
    // host knows that name from when the item was added, and reads the item
    // again on each signal (no bus call in between).
    void rereadsAnItemOnItsSignal()
    {
        Kded kded(u"kded"_s);
        QVERIFY(kded.start());
        QDBusConnection appBus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"app"_s);
        QVERIFY(appBus.isConnected());
        ItemApp app;
        QVERIFY(appBus.registerObject(u"/StatusNotifierItem"_s, &app, QDBusConnection::ExportAllContents));
        QVERIFY(appBus.registerService(u"org.example.App"_s));

        TrayHost host;
        kded.watcher.RegisterStatusNotifierItem(u"org.example.App/StatusNotifierItem"_s);
        QTRY_VERIFY(app.reads > 0);
        // Until the owner has been looked up a signal may pass; then each one counts.
        int before = app.reads;
        for (int round = 0; round < 3; ++round) {
            for (int tries = 0; tries < 50 && app.reads == before; ++tries) {
                Q_EMIT app.NewTitle();
                QTest::qWait(40);
            }
            QVERIFY2(app.reads > before, "the host did not read the item again on NewTitle");
            before = app.reads;
        }
        Q_EMIT kded.watcher.StatusNotifierItemUnregistered(u"org.example.App/StatusNotifierItem"_s);
        QTRY_VERIFY(ids(host).isEmpty());
        appBus.unregisterService(u"org.example.App"_s);
        appBus.unregisterObject(u"/StatusNotifierItem"_s);
        appBus = QDBusConnection(QString());
        QDBusConnection::disconnectFromBus(u"app"_s);
    }

    // TP-23: a submenu whose children have not come (children-display
    // "submenu", filled on its own AboutToShow) is not a leaf: choosing it
    // must not send `clicked`, so it has no action. A real leaf keeps its.
    void aSubmenuWithoutChildrenIsNotALeaf()
    {
        DBusMenuNode lazy;
        lazy.id = 2;
        lazy.properties = {{u"label"_s, u"Recent"_s}, {u"children-display"_s, u"submenu"_s}};
        DBusMenuNode filled;
        filled.id = 4;
        filled.properties = {{u"label"_s, u"More"_s}, {u"children-display"_s, u"submenu"_s}};
        DBusMenuNode inner;
        inner.id = 5;
        inner.properties = {{u"label"_s, u"One"_s}};
        filled.children << inner;
        DBusMenuNode leaf;
        leaf.id = 3;
        leaf.properties = {{u"label"_s, u"Quit"_s}};
        DBusMenuNode root;
        root.children << lazy << leaf << filled;

        const QJsonDocument doc = QJsonDocument::fromJson(dbusMenuDocument(root, u"app/Item"_s, u"App"_s, QString()).toUtf8());
        const QJsonArray items = doc.object().value(u"menu"_s).toObject().value(u"items"_s).toArray();
        QCOMPARE(items.size(), 3);
        QCOMPARE(items[0].toObject().value(u"label"_s).toString(), u"Recent"_s);
        QVERIFY(!items[0].toObject().contains(u"action"_s));
        QVERIFY(!items[1].toObject().contains(u"action"_s));
        QCOMPARE(items[1].toObject().value(u"items"_s).toArray().size(), 1);
        // Quit, at the fan's far end.
        QCOMPARE(items[2].toObject().value(u"action"_s).toObject().value(u"type"_s).toString(), u"tray.menu"_s);
    }

    // Rule 2.29: the app's Quit is pulled past the rim, at the fan's far end,
    // also when it names the app and has no icon; leaving something inside
    // the app is an ordinary slice.
    void quitIsPulledAtTheFarEnd()
    {
        const auto leaf = [](int id, QVariantMap properties) {
            DBusMenuNode n;
            n.id = id;
            n.properties = std::move(properties);
            return n;
        };
        const auto slices = [&leaf](const QVariantMap &first) {
            DBusMenuNode root;
            root.children << leaf(1, first) << leaf(2, {{u"label"_s, u"_Open"_s}});
            const QString document = dbusMenuDocument(root, u"app/Item"_s, u"Sample Player"_s, QString());
            return QJsonDocument::fromJson(document.toUtf8()).object().value(u"menu"_s).toObject().value(u"items"_s).toArray();
        };
        for (const QVariantMap &quit : {QVariantMap{{u"label"_s, u"_Quit"_s}}, QVariantMap{{u"label"_s, u"E_xit"_s}},
                                        QVariantMap{{u"label"_s, u"Quit Sample Player"_s}}, QVariantMap{{u"label"_s, u"Exit sample player"_s}},
                                        QVariantMap{{u"label"_s, u"Ende"_s}, {u"icon-name"_s, u"application-exit"_s}}}) {
            const QJsonArray items = slices(quit);
            QCOMPARE(items.size(), 2);
            QCOMPARE(items[0].toObject().value(u"label"_s).toString(), u"Open"_s);
            QVERIFY(!items[0].toObject().contains(u"icon"_s)); // the engine refuses an icon that is no string
            QCOMPARE(items[1].toObject().value(u"control"_s).toObject().value(u"type"_s).toString(), u"pull"_s);
            QCOMPARE(items[1].toObject().value(u"icon"_s).toString(), u"tt-quit"_s);
        }
        for (const QVariantMap &other : {QVariantMap{{u"label"_s, u"Exit Nodes"_s}, {u"icon-name"_s, u"globe"_s}}, QVariantMap{{u"label"_s, u"Exit full screen"_s}},
                                         QVariantMap{{u"label"_s, u"Quit"_s}, {u"children-display"_s, u"submenu"_s}}}) {
            const QJsonArray items = slices(other);
            QCOMPARE(items[0].toObject().value(u"label"_s).toString(), other.value(u"label"_s).toString());
            QVERIFY(!items[0].toObject().contains(u"control"_s));
        }
        const QJsonArray check = slices({{u"label"_s, u"Quit"_s}, {u"toggle-type"_s, u"checkmark"_s}});
        QCOMPARE(check[0].toObject().value(u"control"_s).toObject().value(u"type"_s).toString(), u"flip"_s);
    }

    // TP-23: a reply that is not (ia{sv}av) is not read.
    void aLayoutOfTheWrongSignatureIsNotRead()
    {
        QDBusArgument wrong;
        wrong << 5;
        const DBusMenuNode node = readDBusMenuLayout(wrong);
        QCOMPARE(node.id, 0);
        QVERIFY(node.properties.isEmpty());
        QVERIFY(node.children.isEmpty());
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
