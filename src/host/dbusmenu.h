// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A tray app's own menu, read over DBusMenu (com.canonical.dbusmenu, the
// StatusNotifierItem's Menu property) and turned into a menu document
// (tick-tock-pie-engine's docs/menu-model.md, version 2) for the tray app's
// pie (rules 2.37, 4.14). Written against the DBusMenu protocol directly:
// libdbusmenuqt is built into plasma-workspace and not installed for others.

#pragma once

#include <QList>
#include <QString>
#include <QVariantMap>

#include <functional>

class QDBusArgument;
class QObject;

struct DBusMenuNode {
    int id = 0;
    QVariantMap properties;
    QList<DBusMenuNode> children;
};

/// Reads GetLayout's (ia{sv}av) structure.
DBusMenuNode readDBusMenuLayout(const QDBusArgument &argument);

/// The menu document for a tray app's pie. The root names the app and its
/// status, which its hub shows (rule 4.14). Items keep the menu's order and
/// ids ("m<id>"); hidden items and separators are left out; mnemonics are
/// removed; disabled items stay, dimmed (rule 2.30); check and radio items
/// are flip slices showing their state (rule 2.26). Every leaf's action is
/// "tray.menu" with args { item, id } for menuEvent().
/// PLACEHOLDER (open point): radio items are flip slices of their own rather
/// than one slice with its options in a ring (rule 2.27), because DBusMenu
/// does not name a radio group.
QString dbusMenuDocument(const DBusMenuNode &root, const QString &itemId, const QString &title, const QString &statusLine);

/// Fetches the layout (calling AboutToShow first, as menus may fill in late):
/// GetLayout's (ia{sv}av) structure as a QDBusArgument in a QVariant, or an
/// invalid QVariant when the app has no menu or does not answer within
/// `timeoutMs` per call. Blocks.
QVariant fetchDBusMenuLayout(const QString &service, const QString &path, int timeoutMs = 500);

/// The same without blocking (open point 23): `done` runs later on
/// `context`'s thread with the layout or an invalid QVariant, and never once
/// `context` is gone. Always later, even with nothing to ask.
void fetchDBusMenuLayoutAsync(const QString &service, const QString &path, QObject *context, std::function<void(const QVariant &layout)> done,
                              int timeoutMs = 500);

/// Fetches the layout and returns the document, or "" when the app has no
/// menu or does not answer within `timeoutMs`. Blocks.
QString fetchDBusMenuDocument(const QString &service, const QString &path, const QString &itemId, const QString &title, const QString &statusLine, int timeoutMs = 500);

/// Tells the app its menu item was chosen ("clicked").
void sendDBusMenuClicked(const QString &service, const QString &path, int id);
