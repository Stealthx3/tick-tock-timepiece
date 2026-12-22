// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mediawatcher.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

namespace
{
const QString mprisPrefix = u"org.mpris.MediaPlayer2."_s;
const QString mprisPath = u"/org/mpris/MediaPlayer2"_s;
const QString playerInterface = u"org.mpris.MediaPlayer2.Player"_s;
const QString rootInterface = u"org.mpris.MediaPlayer2"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;
} // namespace

MediaWatcher::MediaWatcher(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(u"org.freedesktop.DBus"_s,
                u"/org/freedesktop/DBus"_s,
                u"org.freedesktop.DBus"_s,
                u"NameOwnerChanged"_s,
                this,
                SLOT(onNameOwnerChanged(QString, QString, QString)));
    const QStringList names = bus.interface() ? bus.interface()->registeredServiceNames().value() : QStringList();
    for (const QString &name : names) {
        if (name.startsWith(mprisPrefix)) {
            addPlayer(name, bus.interface()->serviceOwner(name).value());
        }
    }
}

QString MediaWatcher::playingIn(const WindowIdentity &window, QString *rule) const
{
    for (auto it = m_players.cbegin(); it != m_players.cend(); ++it) {
        if (!it->playing) {
            continue;
        }
        const QString r = playerMatch({it.key(), it->pid, it->desktopEntry, it->flatpak, it->desktopEntryWmClass}, window);
        if (!r.isEmpty()) {
            if (rule) {
                *rule = r;
            }
            return it.key();
        }
    }
    return {};
}

QStringList MediaWatcher::playing() const
{
    QStringList out;
    for (auto it = m_players.cbegin(); it != m_players.cend(); ++it) {
        if (it->playing) {
            out << it.key();
        }
    }
    return out;
}

QStringList MediaWatcher::describe() const
{
    QStringList out;
    for (auto it = m_players.cbegin(); it != m_players.cend(); ++it) {
        out << u"%1 pid=%2 %3 entry=%4%5"_s.arg(it.key())
                   .arg(it->pid)
                   .arg(it->playing ? u"playing"_s : u"not-playing"_s, it->desktopEntry,
                        it->flatpak.app.isEmpty() ? QString() : u" flatpak=%1/%2"_s.arg(it->flatpak.app, it->flatpak.instance));
    }
    return out;
}

void MediaWatcher::onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)
{
    Q_UNUSED(oldOwner)
    if (!name.startsWith(mprisPrefix)) {
        return;
    }
    if (newOwner.isEmpty()) {
        const auto it = m_players.find(name);
        if (it != m_players.end()) {
            const QString owner = it->owner;
            m_players.erase(it);
            unwatchOwner(owner);
            Q_EMIT changed();
        }
        return;
    }
    addPlayer(name, newOwner);
}

void MediaWatcher::addPlayer(const QString &name, const QString &owner)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // The name changed hands without going free: the old owner's hook goes.
    const QString previous = m_players.value(name).owner;
    Player p;
    p.owner = owner;
    p.pid = bus.interface() ? bus.interface()->servicePid(name).value() : 0;
    p.flatpak = flatpakOf(p.pid); // a Flatpak app's name is its D-Bus proxy's, in the same instance
    // PropertiesChanged arrives from the owner's unique name; one hook per
    // owner, however many player names it holds.
    const bool hooked = ownerInUse(owner);
    m_players.insert(name, p);
    if (!hooked) {
        bus.connect(owner, mprisPath, propertiesInterface, u"PropertiesChanged"_s, this, SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    }
    if (!previous.isEmpty() && previous != owner) {
        unwatchOwner(previous);
    }
    readPlayer(name);
}

bool MediaWatcher::ownerInUse(const QString &owner) const
{
    for (const Player &p : m_players) {
        if (p.owner == owner) {
            return true;
        }
    }
    return false;
}

void MediaWatcher::unwatchOwner(const QString &owner)
{
    if (!owner.isEmpty() && !ownerInUse(owner)) {
        QDBusConnection::sessionBus().disconnect(owner, mprisPath, propertiesInterface, u"PropertiesChanged"_s, this, SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    }
}

void MediaWatcher::readPlayer(const QString &name)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(name, mprisPath, propertiesInterface, u"GetAll"_s);
    msg << playerInterface;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, name](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QVariantMap> reply = *call;
        auto it = m_players.find(name);
        if (it == m_players.end() || reply.isError()) {
            return;
        }
        const bool playing = reply.value().value(u"PlaybackStatus"_s).toString() == u"Playing"_s;
        if (playing != it->playing) {
            it->playing = playing;
            Q_EMIT changed();
        }
    });
    QDBusMessage entry = QDBusMessage::createMethodCall(name, mprisPath, propertiesInterface, u"Get"_s);
    entry << rootInterface << u"DesktopEntry"_s;
    auto *e = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(entry), this);
    connect(e, &QDBusPendingCallWatcher::finished, this, [this, name](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        QDBusPendingReply<QDBusVariant> reply = *call;
        auto it = m_players.find(name);
        if (it != m_players.end() && !reply.isError()) {
            it->desktopEntry = reply.value().variant().toString();
            it->desktopEntryWmClass = startupWmClassOf(it->desktopEntry);
            Q_EMIT changed();
        }
    });
}

void MediaWatcher::onPropertiesChanged(const QString &interface, const QVariantMap &changedProps, const QStringList &invalidated)
{
    Q_UNUSED(invalidated)
    if (interface != playerInterface || !changedProps.contains(u"PlaybackStatus"_s)) {
        return;
    }
    const QString sender = message().service();
    for (auto it = m_players.begin(); it != m_players.end(); ++it) {
        if (it->owner == sender) {
            const bool playing = changedProps.value(u"PlaybackStatus"_s).toString() == u"Playing"_s;
            if (playing != it->playing) {
                it->playing = playing;
                Q_EMIT changed();
            }
        }
    }
}
