// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dbusmenu.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{
const QString menuInterface = u"com.canonical.dbusmenu"_s;
/// GetLayout's reply, and each child inside its array of variants.
const QString layoutSignature = u"(ia{sv}av)"_s;
/// Layouts to fill in on their own AboutToShow are bounded: an app's menu is
/// not trusted with any number of round trips.
constexpr int maxLazySubmenus = 16;

/// A menu entry that is a submenu (children-display "submenu"), whether or not
/// its children have been sent yet.
bool isSubmenu(const DBusMenuNode &node)
{
    return node.properties.value(u"children-display"_s).toString() == u"submenu"_s;
}

/// Submenus without children yet: they fill on their own AboutToShow.
void collectLazySubmenus(const DBusMenuNode &node, QList<int> &ids)
{
    for (const DBusMenuNode &child : node.children) {
        if (ids.size() >= maxLazySubmenus) {
            return;
        }
        if (child.children.isEmpty() && isSubmenu(child)) {
            ids << child.id;
        } else {
            collectLazySubmenus(child, ids);
        }
    }
}

QString withoutMnemonic(const QString &label)
{
    QString out;
    out.reserve(label.size());
    for (qsizetype i = 0; i < label.size(); ++i) {
        if (label[i] == u'_') {
            if (i + 1 < label.size() && label[i + 1] == u'_') {
                out += u'_';
                ++i;
            }
            continue;
        }
        out += label[i];
    }
    return out;
}

/// Whether a leaf is the app's Quit: its icon says so, or its label is
/// "Quit" or "Exit", alone or with the app's title. tick-tock-context-pies
/// knows more of them (other languages, other names of the app); this reader
/// is for builds without it.
bool isQuit(const QString &label, const QString &icon, const QString &appTitle)
{
    if (icon == u"application-exit"_s || icon == u"application-exit-symbolic"_s || icon == u"gtk-quit"_s) {
        return true;
    }
    QString l = label.trimmed();
    if (l.endsWith(u'…')) {
        l.chop(1);
    }
    const auto is = [&l](const QString &wording) {
        return l.compare(wording, Qt::CaseInsensitive) == 0;
    };
    for (const QString &word : {u"Quit"_s, u"Exit"_s}) {
        if (is(word) || (!appTitle.isEmpty() && is(word + u' ' + appTitle))) {
            return true;
        }
    }
    return false;
}

QJsonArray itemsOf(const DBusMenuNode &node, const QString &itemId, const QString &appTitle)
{
    QJsonArray items;
    QJsonArray quits; // at the fan's far end (rule 2.29)
    for (const DBusMenuNode &child : node.children) {
        const QVariantMap &p = child.properties;
        if (!p.value(u"visible"_s, true).toBool() || p.value(u"type"_s).toString() == u"separator"_s) {
            continue;
        }
        QJsonObject item{{u"id"_s, u"m%1"_s.arg(child.id)},
                         {u"label"_s, withoutMnemonic(p.value(u"label"_s).toString())}};
        const QString icon = p.value(u"icon-name"_s).toString();
        if (!icon.isEmpty()) {
            item[u"icon"_s] = icon;
        }
        if (!p.value(u"enabled"_s, true).toBool()) {
            item[u"enabled"_s] = false;
        }
        const QJsonArray children = itemsOf(child, itemId, appTitle);
        bool quit = false;
        if (!children.isEmpty()) {
            item[u"items"_s] = children;
        } else if (!isSubmenu(child)) {
            // A submenu whose children never came (the app did not fill it on
            // AboutToShow) gets no action: choosing it must not send `clicked`
            // to a submenu. Only a real leaf is a "tray.menu" action.
            item[u"action"_s] = QJsonObject{{u"type"_s, u"tray.menu"_s},
                                            {u"args"_s, QJsonObject{{u"item"_s, itemId}, {u"id"_s, QString::number(child.id)}}}};
            const QString toggle = p.value(u"toggle-type"_s).toString();
            if (toggle == u"checkmark"_s || toggle == u"radio"_s) {
                item[u"control"_s] = QJsonObject{{u"type"_s, u"flip"_s}};
                item[u"checked"_s] = p.value(u"toggle-state"_s).toInt() == 1;
            } else if (isQuit(item.value(u"label"_s).toString(), icon, appTitle)) {
                quit = true;
                item[u"control"_s] = QJsonObject{{u"type"_s, u"pull"_s}}; // never run by a click (rule 2.14)
                item[u"icon"_s] = u"tt-quit"_s;
            }
        }
        if (item[u"label"_s].toString().isEmpty()) {
            item[u"label"_s] = item[u"id"_s];
        }
        (quit ? quits : items).append(item);
    }
    for (const QJsonValue &quit : std::as_const(quits)) {
        items.append(quit);
    }
    return items;
}
} // namespace

DBusMenuNode readDBusMenuLayout(const QDBusArgument &argument)
{
    DBusMenuNode node;
    if (argument.currentSignature() != layoutSignature) {
        return node; // not a layout: nothing to read, nothing to misread
    }
    argument.beginStructure();
    argument >> node.id >> node.properties;
    argument.beginArray();
    while (!argument.atEnd()) {
        QDBusVariant child;
        argument >> child;
        const QVariant v = child.variant();
        if (v.canConvert<QDBusArgument>() && v.value<QDBusArgument>().currentSignature() == layoutSignature) {
            node.children << readDBusMenuLayout(v.value<QDBusArgument>());
        }
    }
    argument.endArray();
    argument.endStructure();
    return node;
}

QString dbusMenuDocument(const DBusMenuNode &root, const QString &itemId, const QString &title, const QString &statusLine)
{
    const QJsonArray items = itemsOf(root, itemId, title);
    if (items.isEmpty()) {
        return {};
    }
    QJsonObject menu{{u"id"_s, u"app"_s}, {u"label"_s, title.isEmpty() ? itemId : title}, {u"items"_s, items}};
    if (!statusLine.isEmpty()) {
        menu[u"description"_s] = statusLine;
    }
    const QJsonObject doc{{u"format"_s, u"org.ticktock.menu"_s}, {u"version"_s, 2}, {u"menu"_s, menu}};
    return QString::fromUtf8(QJsonDocument(doc).toJson(QJsonDocument::Compact));
}

namespace
{
bool hasMenu(const QString &service, const QString &path)
{
    return !service.isEmpty() && !path.isEmpty() && path != u"/"_s;
}
QDBusMessage aboutToShow(const QString &service, const QString &path, int id = 0)
{
    QDBusMessage about = QDBusMessage::createMethodCall(service, path, menuInterface, u"AboutToShow"_s);
    about << id;
    return about;
}
QDBusMessage getLayout(const QString &service, const QString &path)
{
    QDBusMessage layout = QDBusMessage::createMethodCall(service, path, menuInterface, u"GetLayout"_s);
    layout << 0 << -1 << QStringList();
    return layout;
}
QVariant layoutOf(const QDBusMessage &reply)
{
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        return {};
    }
    const QVariant layout = reply.arguments().at(1);
    // GetLayout answers (u(ia{sv}av)): anything else is not read.
    if (!layout.canConvert<QDBusArgument>() || layout.value<QDBusArgument>().currentSignature() != layoutSignature) {
        return {};
    }
    return layout;
}
/// The ids of the layout's submenus that have no children yet, or none.
QList<int> lazySubmenus(const QVariant &layout)
{
    QList<int> ids;
    if (layout.isValid()) {
        collectLazySubmenus(readDBusMenuLayout(layout.value<QDBusArgument>()), ids);
    }
    return ids;
}
}

QVariant fetchDBusMenuLayout(const QString &service, const QString &path, int timeoutMs)
{
    if (!hasMenu(service, path)) {
        return {};
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.call(aboutToShow(service, path), QDBus::Block, timeoutMs);
    const QVariant layout = layoutOf(bus.call(getLayout(service, path), QDBus::Block, timeoutMs));
    // Submenus that fill on their own AboutToShow: ask, then read again.
    const QList<int> lazy = lazySubmenus(layout);
    if (lazy.isEmpty()) {
        return layout;
    }
    for (int id : lazy) {
        bus.call(aboutToShow(service, path, id), QDBus::Block, timeoutMs);
    }
    const QVariant filled = layoutOf(bus.call(getLayout(service, path), QDBus::Block, timeoutMs));
    return filled.isValid() ? filled : layout;
}

void fetchDBusMenuLayoutAsync(const QString &service, const QString &path, QObject *context, std::function<void(const QVariant &layout)> done, int timeoutMs)
{
    if (!hasMenu(service, path)) {
        QMetaObject::invokeMethod(context, [done] { done({}); }, Qt::QueuedConnection);
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    auto *about = new QDBusPendingCallWatcher(bus.asyncCall(aboutToShow(service, path), timeoutMs), context);
    // AboutToShow's answer does not matter (many apps do not implement it):
    // the layout is read once it has answered, failed or timed out.
    QObject::connect(about, &QDBusPendingCallWatcher::finished, context, [service, path, context, done, timeoutMs](QDBusPendingCallWatcher *about) {
        about->deleteLater();
        auto *layout = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(getLayout(service, path), timeoutMs), context);
        QObject::connect(layout, &QDBusPendingCallWatcher::finished, context, [service, path, context, done, timeoutMs](QDBusPendingCallWatcher *layout) {
            layout->deleteLater();
            const QVariant first = layoutOf(layout->reply());
            // Submenus that fill on their own AboutToShow: ask each, then
            // read the layout once more (the answers may arrive in any order).
            const QList<int> lazy = lazySubmenus(first);
            if (lazy.isEmpty()) {
                done(first);
                return;
            }
            auto waiting = std::make_shared<int>(lazy.size());
            for (int id : lazy) {
                auto *sub = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(aboutToShow(service, path, id), timeoutMs), context);
                QObject::connect(sub, &QDBusPendingCallWatcher::finished, context, [=](QDBusPendingCallWatcher *answered) {
                    answered->deleteLater();
                    if (--*waiting > 0) {
                        return;
                    }
                    auto *again = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(getLayout(service, path), timeoutMs), context);
                    QObject::connect(again, &QDBusPendingCallWatcher::finished, context, [first, done](QDBusPendingCallWatcher *reread) {
                        reread->deleteLater();
                        const QVariant filled = layoutOf(reread->reply());
                        done(filled.isValid() ? filled : first);
                    });
                });
            }
        });
    });
}

void sendDBusMenuClicked(const QString &service, const QString &path, int id)
{
    QDBusMessage event = QDBusMessage::createMethodCall(service, path, menuInterface, u"Event"_s);
    event << id << u"clicked"_s << QVariant::fromValue(QDBusVariant(0)) << uint(QDateTime::currentSecsSinceEpoch());
    QDBusConnection::sessionBus().asyncCall(event);
}
