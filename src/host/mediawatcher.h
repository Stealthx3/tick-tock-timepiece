// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which apps are playing media, for the sliver (rule 4.19). The
// window-management protocol says nothing about media, so this reads the MPRIS
// players on the session bus (org.mpris.MediaPlayer2.*): their PlaybackStatus,
// the process that owns each bus name, its Flatpak instance, and their
// DesktopEntry. A window plays media when a playing player matches it by
// playerMatch() (playermatch.h): its process, its Flatpak instance, its app
// id, its Flatpak app, or last its app name.

#pragma once

#include <QDBusContext>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

#include "playermatch.h"

class MediaWatcher : public QObject, protected QDBusContext
{
    Q_OBJECT

public:
    explicit MediaWatcher(QObject *parent = nullptr);

    /// The bus name of a playing player that plays in `window`, or empty;
    /// `rule` gets the rule it matched by (playerMatch()).
    QString playingIn(const WindowIdentity &window, QString *rule = nullptr) const;
    /// The bus names of the players playing now.
    QStringList playing() const;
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
        QString desktopEntryWmClass; ///< The StartupWMClass of its desktop file.
        FlatpakInstance flatpak; ///< Of the owner process.
        bool playing = false;
    };
    void addPlayer(const QString &name, const QString &owner);
    void readPlayer(const QString &name);
    bool ownerInUse(const QString &owner) const;
    /// Drops the PropertiesChanged hook of an owner no player uses any more.
    void unwatchOwner(const QString &owner);

    QHash<QString, Player> m_players; ///< By well-known name.
};
