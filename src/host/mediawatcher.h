// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which apps are playing media, for the sliver (rule 4.19). The
// window-management protocol says nothing about media, so this reads the MPRIS
// players on the session bus (org.mpris.MediaPlayer2.*): their PlaybackStatus,
// the process that owns each bus name, and their DesktopEntry. A window plays
// media when a playing player belongs to its process, or names its app id.
// PLACEHOLDER matching (open point): a player in a helper process (some
// browsers, Flatpak's D-Bus proxy) does not match its window by process.

#pragma once

#include <QDBusContext>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

class MediaWatcher : public QObject, protected QDBusContext
{
    Q_OBJECT

public:
    explicit MediaWatcher(QObject *parent = nullptr);

    bool isPlaying(uint pid, const QString &appId) const;
    /// "bus name pid status entry" per player, for logs and tests.
    QStringList describe() const;

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    struct Player {
        QString owner; ///< Unique bus name.
        uint pid = 0;
        QString desktopEntry;
        bool playing = false;
    };
    void addPlayer(const QString &name, const QString &owner);
    void readPlayer(const QString &name);
    bool ownerInUse(const QString &owner) const;
    /// Drops the PropertiesChanged hook of an owner no player uses any more.
    void unwatchOwner(const QString &owner);

    QHash<QString, Player> m_players; ///< By well-known name.
};
