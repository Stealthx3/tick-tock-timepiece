// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "homelink.h"
#include "dbusintrospection.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>
#include <QTimer>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcHome, "ticktock.timepiece.home")

namespace
{
const QString homeService = u"org.ticktock.Home"_s;
const QString homePath = u"/Home"_s;
const QString homeInterface = u"org.ticktock.Home"_s;
const QString method = u"SummonAnchored"_s;
const QString signature = u"iiss"_s;
constexpr int askAgainMs = 500; ///< A home that did not answer what it offers is asked again after this,
constexpr int askAgainTimes = 20; ///< at most this often.
constexpr int stayingMs = 60000; ///< An app may take long to start; a home that goes away answers at once.

} // namespace

HomeLink::HomeLink(QObject *parent, const QDBusConnection &bus)
    : QObject(parent)
    , m_bus(bus)
{
    auto *w = new QDBusServiceWatcher(homeService, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        m_askedAgain = 0;
        check();
    });
    m_bus.connect(homeService, homePath, homeInterface, u"MenuItemChanged"_s, this, SIGNAL(itemChanged(QString, QString)));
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
        if (reply.errorName() == u"org.freedesktop.DBus.Error.NoReply"_s && m_askedAgain < askAgainTimes) {
            // There, but busy: tick-tock-home's start can hold its event loop
            // longer than we wait. Asked again, or the clock kept the
            // placeholder home pie until home started anew.
            ++m_askedAgain;
            QTimer::singleShot(askAgainMs, this, &HomeLink::check);
            return;
        }
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
            m_hostMenuAvailable = false;
            setAvailable(false);
            setMenuAvailable(false);
            return;
        }
        const QString xml = reply.arguments().first().toString();
        // Each method with exactly the expected in-arguments.
        const auto offers = [&xml](const QString &name, const QString &expected) {
            bool found = false;
            const QString sig = inSignature(xml, homeInterface, name, &found);
            if (found && sig != expected) {
                qCWarning(lcHome) << "org.ticktock.Home has" << name << "(" << sig << "), not (" << expected << "): not used";
            }
            return found && sig == expected;
        };
        // SummonAnchoredKeyed(iisss) (tick-tock-home-search#16): the same,
        // with the fan's zoom key, so it remembers its own zoom.
        m_keyed = offers(u"SummonAnchoredKeyed"_s, u"iisss"_s);
        setAvailable(m_keyed || offers(method, signature));
        m_hostMenuAvailable = offers(u"HostMenu"_s, QString()) && offers(u"ActivateStaying"_s, u"s"_s);
        setMenuAvailable(offers(u"Menu"_s, QString()) && offers(u"Activate"_s, u"s"_s));
    });
}

void HomeLink::setMenuAvailable(bool on)
{
    if (on != m_menuAvailable) {
        m_menuAvailable = on;
        qCInfo(lcHome) << "tick-tock-home's Menu and Activate" << (on ? "are available" : "are not available");
        Q_EMIT availableChanged();
    }
}

QString HomeLink::menu()
{
    if (!m_menuAvailable) {
        return {};
    }
    // Blocking but short: the menu is needed before the fan can open.
    m_hostMenu = m_showsMusic && m_hostMenuAvailable;
    QDBusMessage call = QDBusMessage::createMethodCall(homeService, homePath, homeInterface, m_hostMenu ? u"HostMenu"_s : u"Menu"_s);
    const QDBusMessage reply = m_bus.call(call, QDBus::Block, 500);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        qCWarning(lcHome) << call.member() << "failed:" << reply.errorName() << reply.errorMessage();
        if (reply.errorName() == u"org.freedesktop.DBus.Error.UnknownMethod"_s || reply.errorName() == u"org.freedesktop.DBus.Error.ServiceUnknown"_s) {
            setMenuAvailable(false);
        }
        return {};
    }
    return reply.arguments().first().toString();
}

void HomeLink::activate(const QString &path)
{
    if (m_hostMenu) {
        // Answered once the action has run, such as an app that has started.
        QDBusMessage call = QDBusMessage::createMethodCall(homeService, homePath, homeInterface, u"ActivateStaying"_s);
        call << path;
        qCInfo(lcHome) << "ActivateStaying" << path;
        auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, stayingMs), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, path](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            const QDBusMessage reply = c->reply();
            if (reply.type() == QDBusMessage::ErrorMessage) {
                // Home went away, or the slice did since the menu was read.
                qCWarning(lcHome) << "ActivateStaying(" << path << ") failed:" << reply.errorName() << reply.errorMessage();
                Q_EMIT ran(path, tr("That did not work")); // PLACEHOLDER words
                return;
            }
            Q_EMIT ran(path, reply.arguments().value(0).toString());
        });
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(homeService, homePath, homeInterface, u"Activate"_s);
    call << path;
    qCInfo(lcHome) << "Activate" << path;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [path](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            qCWarning(lcHome) << "Activate(" << path << ") failed:" << reply.errorName() << reply.errorMessage();
        } else if (!reply.arguments().isEmpty() && !reply.arguments().first().toBool()) {
            qCWarning(lcHome) << "tick-tock-home refused" << path << "(unknown, dimmed or a submenu)";
        }
    });
}

bool HomeLink::summon(qreal x, qreal y, const QString &anchor)
{
    if (!m_available) {
        return false;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(homeService, homePath, homeInterface, m_keyed ? u"SummonAnchoredKeyed"_s : method);
    call << int(qRound(m_origin.x() + x)) << int(qRound(m_origin.y() + y)) << anchor << m_screen;
    if (m_keyed) {
        call << u"timepiece/home"_s; // the clock's home fan remembers its own zoom
    }
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 2000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusMessage reply = c->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            // InvalidArgs (an unknown anchor or screen) opens nothing there:
            // the placeholder opens here instead.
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
