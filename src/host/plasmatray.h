// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plasma's system tray settings, read live (the maintainer, 2026-12-12): a
// tray app with no Tick-Tock setting shows in The Timepiece's bands as it
// does in Plasma's system tray. Plasma keeps them in
// plasma-org.kde.plasma.desktop-appletsrc, in the [General] group of each
// containment whose plugin is org.kde.plasma.private.systemtray:
//   shownItems=KeePassXC,Nextcloud      (StatusNotifierItem Ids)
//   hiddenItems=spotify-client
//   showAllItems=true
// The mapping to a visibility is the core's (tray.h, trayVisibilityFromPlasma).

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

class PlasmaTray : public QObject
{
    Q_OBJECT

public:
    /// Where Plasma writes it: plasma-org.kde.plasma.desktop-appletsrc in
    /// the user's config folder ($XDG_CONFIG_HOME).
    static QString defaultPath();
    /// The settings in `path` as { showAll: bool, shown: [Ids], hidden:
    /// [Ids], sources: ["applet 370", "containment 8", …] }, or empty when
    /// there is no such file or it holds no system tray. A system tray keeps
    /// its lists in its applet in a panel (org.kde.plasma.systemtray, Plasma
    /// 6.6) or in a containment of its own (org.kde.plasma.private.systemtray,
    /// which an applet may name in SystrayContainmentId); both are read, by
    /// number. With several system trays (one per panel), an app shown in any
    /// is shown, hidden in any is hidden, and showAll in any shows all.
    static QVariantMap read(const QString &path);

    /// Reads `path` now, and again whenever the file changes (Plasma
    /// rewrites it whole, so its folder is watched too).
    explicit PlasmaTray(const QString &path, QObject *parent = nullptr);
    QVariantMap settings() const
    {
        return m_settings;
    }

Q_SIGNALS:
    /// The settings read differ from the last ones.
    void changed();

private:
    void reread();

    QString m_path;
    QVariantMap m_settings;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
};
