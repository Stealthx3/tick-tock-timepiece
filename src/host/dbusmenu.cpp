// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dbusmenu.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusVariant>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace
{
const QString menuInterface = u"com.canonical.dbusmenu"_s;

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

QJsonArray itemsOf(const DBusMenuNode &node, const QString &itemId)
{
    QJsonArray items;
    for (const DBusMenuNode &child : node.children) {
        const QVariantMap &p = child.properties;
        if (!p.value(u"visible"_s, true).toBool() || p.value(u"type"_s).toString() == u"separator"_s) {
            continue;
        }
        QJsonObject item{{u"id"_s, u"m%1"_s.arg(child.id)},
                         {u"label"_s, withoutMnemonic(p.value(u"label"_s).toString())}};
        if (const QString icon = p.value(u"icon-name"_s).toString(); !icon.isEmpty()) {
            item[u"icon"_s] = icon;
        }
        if (!p.value(u"enabled"_s, true).toBool()) {
            item[u"enabled"_s] = false;
        }
        const QJsonArray children = itemsOf(child, itemId);
        if (!children.isEmpty()) {
            item[u"items"_s] = children;
        } else {
            item[u"action"_s] = QJsonObject{{u"type"_s, u"tray.menu"_s},
                                            {u"args"_s, QJsonObject{{u"item"_s, itemId}, {u"id"_s, QString::number(child.id)}}}};
            const QString toggle = p.value(u"toggle-type"_s).toString();
            if (toggle == u"checkmark"_s || toggle == u"radio"_s) {
                item[u"control"_s] = QJsonObject{{u"type"_s, u"flip"_s}};
                item[u"checked"_s] = p.value(u"toggle-state"_s).toInt() == 1;
            }
        }
        if (item[u"label"_s].toString().isEmpty()) {
            item[u"label"_s] = item[u"id"_s];
        }
        items.append(item);
    }
    return items;
}
} // namespace

DBusMenuNode readDBusMenuLayout(const QDBusArgument &argument)
{
    DBusMenuNode node;
    argument.beginStructure();
    argument >> node.id >> node.properties;
    argument.beginArray();
    while (!argument.atEnd()) {
        QDBusVariant child;
        argument >> child;
        const QVariant v = child.variant();
        if (v.canConvert<QDBusArgument>()) {
            node.children << readDBusMenuLayout(v.value<QDBusArgument>());
        }
    }
    argument.endArray();
    argument.endStructure();
    return node;
}

QString dbusMenuDocument(const DBusMenuNode &root, const QString &itemId, const QString &title, const QString &statusLine)
{
    const QJsonArray items = itemsOf(root, itemId);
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

QString fetchDBusMenuDocument(const QString &service, const QString &path, const QString &itemId, const QString &title, const QString &statusLine, int timeoutMs)
{
    if (service.isEmpty() || path.isEmpty() || path == u"/"_s) {
        return {};
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage about = QDBusMessage::createMethodCall(service, path, menuInterface, u"AboutToShow"_s);
    about << 0;
    bus.call(about, QDBus::Block, timeoutMs);

    QDBusMessage layout = QDBusMessage::createMethodCall(service, path, menuInterface, u"GetLayout"_s);
    layout << 0 << -1 << QStringList();
    const QDBusMessage reply = bus.call(layout, QDBus::Block, timeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        return {};
    }
    const DBusMenuNode root = readDBusMenuLayout(reply.arguments().at(1).value<QDBusArgument>());
    return dbusMenuDocument(root, itemId, title, statusLine);
}

void sendDBusMenuClicked(const QString &service, const QString &path, int id)
{
    QDBusMessage event = QDBusMessage::createMethodCall(service, path, menuInterface, u"Event"_s);
    event << id << u"clicked"_s << QVariant::fromValue(QDBusVariant(0)) << uint(QDateTime::currentSecsSinceEpoch());
    QDBusConnection::sessionBus().asyncCall(event);
}
