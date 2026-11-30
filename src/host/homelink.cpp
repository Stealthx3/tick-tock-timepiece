// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "homelink.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcHome, "ticktock.timepiece.home")

namespace
{
const QString homeService = u"org.ticktock.Home"_s;
const QString homePath = u"/Home"_s;
const QString homeInterface = u"org.ticktock.Home"_s;
const QString method = u"SummonAnchored"_s;
const QString signature = u"iiss"_s;

// The in-arguments' types of `name` in `interface`, from introspection XML.
QString inSignature(const QString &xml, const QString &interface, const QString &name, bool *found)
{
    *found = false;
    QXmlStreamReader r(xml);
    QString currentInterface;
    bool inMethod = false;
    QString sig;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto attr = r.attributes();
            if (r.name() == u"interface"_s) {
                currentInterface = attr.value(u"name"_s).toString();
            } else if (r.name() == u"method"_s && currentInterface == interface && attr.value(u"name"_s) == name) {
                inMethod = true;
                *found = true;
            } else if (r.name() == u"arg"_s && inMethod) {
                const QString direction = attr.hasAttribute(u"direction"_s) ? attr.value(u"direction"_s).toString() : u"in"_s;
                if (direction == u"in"_s) {
                    sig += attr.value(u"type"_s).toString();
                }
            }
        } else if (r.isEndElement() && r.name() == u"method"_s && inMethod) {
            return sig;
        }
    }
    return sig;
}
} // namespace

HomeLink::HomeLink(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *w = new QDBusServiceWatcher(homeService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, &HomeLink::check);
    check();
}

void HomeLink::setScreen(const QPointF &origin, const QString &name)
{
    m_origin = origin;
    m_screen = name;
}

void HomeLink::setAvailable(bool on)
{
    if (on != m_available) {
        m_available = on;
        qCInfo(lcHome) << "tick-tock-home's anchored summon" << (on ? "is available" : "is not available");
        Q_EMIT availableChanged();
    }
}

void HomeLink::check()
{
    QDBusMessage call = QDBusMessage::createMethodCall(homeService, homePath, u"org.freedesktop.DBus.Introspectable"_s, u"Introspect"_s);
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            setAvailable(false);
            return;
        }
        bool found = false;
        const QString sig = inSignature(reply.arguments().first().toString(), homeInterface, method, &found);
        if (found && sig != signature) {
            qCWarning(lcHome) << "org.ticktock.Home has SummonAnchored(" << sig << "), not (" << signature << "): using the placeholder home menu";
        }
        setAvailable(found && sig == signature);
    });
}

bool HomeLink::summon(qreal x, qreal y, const QString &anchor)
{
    if (!m_available) {
        return false;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(homeService, homePath, homeInterface, method);
    call << int(qRound(m_origin.x() + x)) << int(qRound(m_origin.y() + y)) << anchor << m_screen;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            qCWarning(lcHome) << "SummonAnchored failed:" << reply.errorName() << reply.errorMessage();
            if (reply.errorName() == u"org.freedesktop.DBus.Error.UnknownMethod"_s || reply.errorName() == u"org.freedesktop.DBus.Error.ServiceUnknown"_s) {
                setAvailable(false);
            }
            Q_EMIT summonFailed();
        }
    });
    qCInfo(lcHome) << "home pie from tick-tock-home at" << m_origin.x() + x << m_origin.y() + y << anchor << m_screen;
    return true;
}
