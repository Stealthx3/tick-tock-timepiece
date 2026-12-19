// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// timepiece-test-trayapp <log file> [--pixmap | --named-quit | --theme-path DIR]: a tray app for the end-to-end tests, made
// the way real KDE apps make one (KStatusNotifierItem). It asks for attention,
// so it shows in a band by default (rule 4.12), and its menu has Open, a
// checkable Mute and the standard Quit. It logs "activated" and "open".
// With --pixmap it is "Pixmap tray" and sends its icon only as a pixmap
// (IconPixmap, no icon name), red, as some apps do. With --theme-path DIR
// it is "Own icon tray" and ships its icon itself: a blue 48 px and a green
// 16 px PNG in an icon theme under DIR, named in IconName, with DIR as its
// IconThemePath. With --named-quit it is "Sample Player", whose menu starts
// with "Quit Sample Player", with no icon, then Open and Exit Nodes; it logs
// "quit", "open" and "nodes". KStatusNotifierItem cannot set IconThemePath,
// so with --theme-path it serves a bare org.kde.StatusNotifierItem itself.

#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QImage>
#include <QFile>
#include <QMenu>
#include <QPixmap>

#include <KStatusNotifierItem>

namespace
{
class OwnIconItem : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QString IconName READ iconName)
    Q_PROPERTY(QString IconThemePath READ iconThemePath)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
public:
    explicit OwnIconItem(const QString &themePath)
        : m_themePath(themePath)
    {
    }
    QString category() const
    {
        return QStringLiteral("ApplicationStatus");
    }
    QString id() const
    {
        return QStringLiteral("ticktock-test-tray-own-icon");
    }
    QString title() const
    {
        return QStringLiteral("Own icon tray");
    }
    QString status() const
    {
        return QStringLiteral("NeedsAttention");
    }
    QString iconName() const
    {
        return QStringLiteral("ticktock-test-own-icon");
    }
    QString iconThemePath() const
    {
        return m_themePath;
    }
    bool itemIsMenu() const
    {
        return false;
    }
public Q_SLOTS:
    void Activate(int, int)
    {
    }

private:
    QString m_themePath;
};

void writeIcon(const QString &dir, int size, Qt::GlobalColor colour)
{
    const QString folder = QStringLiteral("%1/hicolor/%2x%2/apps").arg(dir).arg(size);
    QDir().mkpath(folder);
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(colour);
    image.save(folder + QStringLiteral("/ticktock-test-own-icon.png"));
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc < 2) {
        return 2;
    }
    const QString logPath = QString::fromLocal8Bit(argv[1]);
    const auto log = [logPath](const QByteArray &line) {
        QFile f(logPath);
        if (f.open(QIODevice::Append)) {
            f.write(line + '\n');
        }
    };
    if (argc > 3 && qstrcmp(argv[2], "--theme-path") == 0) {
        const QString dir = QString::fromLocal8Bit(argv[3]);
        writeIcon(dir, 16, Qt::green);
        writeIcon(dir, 48, Qt::blue);
        OwnIconItem item(dir);
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.registerObject(QStringLiteral("/StatusNotifierItem"), &item, QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSlots);
        QDBusMessage reg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
                                                          QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("RegisterStatusNotifierItem"));
        reg << bus.baseService();
        bus.call(reg);
        log("ready");
        return app.exec();
    }
    const bool pixmapOnly = argc > 2 && qstrcmp(argv[2], "--pixmap") == 0;
    const bool namedQuit = argc > 2 && qstrcmp(argv[2], "--named-quit") == 0;
    KStatusNotifierItem item(pixmapOnly ? QStringLiteral("ticktock-test-tray-pixmap")
                                 : namedQuit ? QStringLiteral("ticktock-test-tray-quit")
                                             : QStringLiteral("ticktock-test-tray"));
    item.setTitle(pixmapOnly ? QStringLiteral("Pixmap tray") : namedQuit ? QStringLiteral("Sample Player") : QStringLiteral("Test tray"));
    if (pixmapOnly) {
        QPixmap red(32, 32);
        red.fill(Qt::red);
        item.setIconByPixmap(QIcon(red));
    } else {
        item.setIconByName(QStringLiteral("dialog-information"));
    }
    // TICKTOCK_TEST_TRAY_CATEGORY=SystemServices: a system item, not an app
    // (the plasmatray case: only apps show by default).
    item.setCategory(qgetenv("TICKTOCK_TEST_TRAY_CATEGORY") == "SystemServices" ? KStatusNotifierItem::SystemServices
                                                                                : KStatusNotifierItem::ApplicationStatus);
    // TICKTOCK_TEST_TRAY_STATUS=Passive or Active: another status than the
    // default NeedsAttention (the plasmatray case).
    const QByteArray status = qgetenv("TICKTOCK_TEST_TRAY_STATUS");
    item.setStatus(status == "Passive" ? KStatusNotifierItem::Passive
                       : status == "Active" ? KStatusNotifierItem::Active
                                            : KStatusNotifierItem::NeedsAttention);
    auto *menu = new QMenu;
    if (namedQuit) {
        item.setStandardActionsEnabled(false); // its own Quit only
        QObject::connect(menu->addAction(QStringLiteral("Quit Sample Player")), &QAction::triggered, [&] {
            log("quit");
        });
    }
    QObject::connect(menu->addAction(QStringLiteral("Open")), &QAction::triggered, [&] {
        log("open");
    });
    if (namedQuit) {
        QObject::connect(menu->addAction(QIcon::fromTheme(QStringLiteral("globe")), QStringLiteral("Exit Nodes")), &QAction::triggered, [&] {
            log("nodes");
        });
        item.setContextMenu(menu);
        log("ready");
        return app.exec();
    }
    QAction *mute = menu->addAction(QStringLiteral("Mute"));
    mute->setCheckable(true);
    QObject::connect(mute, &QAction::toggled, [&](bool on) {
        log(on ? "mute on" : "mute off");
    });
    item.setContextMenu(menu);
    QObject::connect(&item, &KStatusNotifierItem::activateRequested, [&](bool, const QPoint &) {
        log("activated");
    });
    log("ready");
    return app.exec();
}

#include "trayapp.moc"
