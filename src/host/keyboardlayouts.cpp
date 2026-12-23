// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "keyboardlayouts.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>

#include <memory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcLayouts, "org.ticktock.timepiece.layouts", QtInfoMsg)

namespace
{
const QString service = u"org.kde.keyboard"_s;
const QString path = u"/Layouts"_s;
const QString interface = u"org.kde.KeyboardLayouts"_s;
}

KeyboardLayouts::KeyboardLayouts(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &KeyboardLayouts::read);
    m_bus.connect(service, path, interface, u"layoutChanged"_s, this, SLOT(onLayoutChanged(uint)));
    m_bus.connect(service, path, interface, u"layoutListChanged"_s, this, SLOT(read()));
    read();
}

void KeyboardLayouts::read()
{
    // The list, then the one in use; both answers before anything shows.
    const int generation = ++m_generation;
    auto layouts = std::make_shared<QVariantList>();
    auto current = std::make_shared<int>(-1);
    auto ok = std::make_shared<bool>(false);
    auto left = std::make_shared<int>(2);
    const auto done = [this, generation, layouts, current, ok, left] {
        if (--*left > 0 || generation != m_generation) {
            return;
        }
        const bool available = *ok;
        const int index = available && *current < layouts->size() ? *current : -1;
        if (available != m_available || *layouts != m_layouts || index != m_current) {
            m_available = available;
            m_layouts = available ? *layouts : QVariantList();
            m_current = index;
            qCInfo(lcLayouts) << "keyboard layouts:" << m_layouts.size() << "in use" << m_current;
            Q_EMIT changed();
        }
    };
    auto *list = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(service, path, interface, u"getLayoutsList"_s)), this);
    connect(list, &QDBusPendingCallWatcher::finished, this, [layouts, ok, done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            *ok = true;
            const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
            arg.beginArray();
            while (!arg.atEnd()) {
                QString shortName;
                QString displayName;
                QString longName;
                arg.beginStructure();
                arg >> shortName >> displayName >> longName;
                arg.endStructure();
                layouts->append(QVariantMap{{u"code"_s, displayName.isEmpty() ? shortName : displayName},
                                            {u"name"_s, longName.isEmpty() ? shortName : longName}});
            }
            arg.endArray();
        }
        done();
    });
    auto *now = new QDBusPendingCallWatcher(m_bus.asyncCall(QDBusMessage::createMethodCall(service, path, interface, u"getLayout"_s)), this);
    connect(now, &QDBusPendingCallWatcher::finished, this, [current, done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            *current = int(reply.arguments().first().toUInt());
        }
        done();
    });
}

void KeyboardLayouts::onLayoutChanged(uint index)
{
    const int i = int(index) < m_layouts.size() ? int(index) : -1;
    if (i != m_current) {
        m_current = i;
        Q_EMIT changed();
    }
}

void KeyboardLayouts::setLayout(int index)
{
    if (index < 0 || index >= m_layouts.size()) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, u"setLayout"_s);
    call << uint(index);
    m_bus.asyncCall(call);
}

void KeyboardLayouts::next()
{
    m_bus.asyncCall(QDBusMessage::createMethodCall(service, path, interface, u"switchToNextLayout"_s));
}
