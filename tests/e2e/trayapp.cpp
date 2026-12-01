// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// timepiece-test-trayapp <log file> [--pixmap]: a tray app for the end-to-end tests, made
// the way real KDE apps make one (KStatusNotifierItem). It asks for attention,
// so it shows in a band by default (rule 4.12), and its menu has Open, a
// checkable Mute and the standard Quit. It logs "activated" and "open".
// With --pixmap it is "Pixmap tray" and sends its icon only as a pixmap
// (IconPixmap, no icon name), red, as some apps do.

#include <QApplication>
#include <QFile>
#include <QMenu>
#include <QPixmap>

#include <KStatusNotifierItem>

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
    const bool pixmapOnly = argc > 2 && qstrcmp(argv[2], "--pixmap") == 0;
    KStatusNotifierItem item(pixmapOnly ? QStringLiteral("ticktock-test-tray-pixmap") : QStringLiteral("ticktock-test-tray"));
    item.setTitle(pixmapOnly ? QStringLiteral("Pixmap tray") : QStringLiteral("Test tray"));
    if (pixmapOnly) {
        QPixmap red(32, 32);
        red.fill(Qt::red);
        item.setIconByPixmap(QIcon(red));
    } else {
        item.setIconByName(QStringLiteral("dialog-information"));
    }
    item.setCategory(KStatusNotifierItem::ApplicationStatus);
    item.setStatus(KStatusNotifierItem::NeedsAttention);
    auto *menu = new QMenu;
    QObject::connect(menu->addAction(QStringLiteral("Open")), &QAction::triggered, [&] {
        log("open");
    });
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
