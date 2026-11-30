// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "windowslink.h"
#include "dbusintrospection.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcWindows, "ticktock.timepiece.windows")

namespace
{
const QString windowsService = u"org.ticktock.Windows"_s;
const QString windowsPath = u"/Windows"_s;
const QString windowsInterface = u"org.ticktock.Windows"_s;
} // namespace

WindowsLink::WindowsLink(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *w = new QDBusServiceWatcher(windowsService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, &WindowsLink::check);
    m_bus.connect(windowsService, windowsPath, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    m_poll.setInterval(pollMs);
    connect(&m_poll, &QTimer::timeout, this, &WindowsLink::poll);
    check();
}

void WindowsLink::setState(bool available, bool open)
{
    open = open && available;
    if (available != m_available) {
        qCInfo(lcWindows) << "tick-tock-windows' overview" << (available ? "is available" : "is not available");
    }
    if (available != m_available || open != m_open) {
        m_available = available;
        m_open = open;
        Q_EMIT changed();
    }
    if (m_available && !m_poll.isActive()) {
        m_poll.start();
    } else if (!m_available) {
        m_poll.stop();
    }
}

void WindowsLink::check()
{
    QDBusMessage call = QDBusMessage::createMethodCall(windowsService, windowsPath, u"org.freedesktop.DBus.Introspectable"_s, u"Introspect"_s);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            setState(false, false);
            return;
        }
        const QString xml = reply.arguments().first().toString();
        bool found = false;
        const QString sig = inSignature(xml, windowsInterface, u"ShowOverview"_s, &found);
        if (found && sig != u"s"_s) {
            qCWarning(lcWindows) << "org.ticktock.Windows has ShowOverview(" << sig << "), not (s): not used";
        }
        const bool offers = found && sig == u"s"_s && hasProperty(xml, windowsInterface, u"OverviewOpen"_s, u"b"_s);
        setState(offers, m_open);
        if (offers) {
            poll();
        }
    });
}

void WindowsLink::poll()
{
    if (!m_available) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(windowsService, windowsPath, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    call << windowsInterface << u"OverviewOpen"_s;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            setState(m_available, reply.arguments().first().value<QDBusVariant>().variant().toBool());
        } else if (reply.errorName() == u"org.freedesktop.DBus.Error.ServiceUnknown"_s) {
            setState(false, false);
        }
    });
}

void WindowsLink::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    if (interface == windowsInterface && changed.contains(u"OverviewOpen"_s)) {
        setState(m_available, changed.value(u"OverviewOpen"_s).toBool());
    }
}

bool WindowsLink::showOverview(const QString &source)
{
    if (!m_available) {
        return false;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(windowsService, windowsPath, windowsInterface, u"ShowOverview"_s);
    call << source;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            qCWarning(lcWindows) << "ShowOverview failed:" << reply.errorName() << reply.errorMessage();
            if (reply.errorName() == u"org.freedesktop.DBus.Error.UnknownMethod"_s || reply.errorName() == u"org.freedesktop.DBus.Error.ServiceUnknown"_s) {
                setState(false, false);
            }
        } else {
            poll(); // light the button at once
        }
    });
    qCInfo(lcWindows) << "overview from" << source;
    return true;
}
