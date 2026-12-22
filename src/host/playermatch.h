// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which window an MPRIS player plays in, for the sliver (rule 4.19). A
// player and its window do not always share a process: a Flatpak app's bus
// name is owned by its xdg-dbus-proxy, and some browsers play in a helper.
// So a player matches a window by the first of these that holds
// (the maintainer's workstation, 2026-12-13, a Flatpak player that never
// slivered):
//   pid               the bus name's owner is the window's process
//   flatpak instance  both run in the same Flatpak instance (its systemd
//                     scope app-flatpak-<app>-<instance>.scope, which holds
//                     the proxy too)
//   desktop entry     the player's DesktopEntry is the window's app id, its
//                     launcher's desktop id or its Flatpak app (case aside,
//                     without ".desktop"); or that desktop file's
//                     StartupWMClass is the window's app id (Plasma 6.9's
//                     libtaskmanager no longer resolves a Wayland window by
//                     StartupWMClass, so the window keeps its raw app id)
//   flatpak app       the player runs in the Flatpak app the window names
//   bus name          last resort: the bus name's stem
//                     (org.mpris.MediaPlayer2.<Stem>[.<instance>]) is the
//                     window's app id or name, or its program's name, letters
//                     and digits only, case aside ("IcefinPlayer" and
//                     "icefin-player")

#pragma once

#include <QString>
#include <QStringList>

struct FlatpakInstance {
    QString app; ///< io.github.example.Player, or empty outside Flatpak.
    QString instance; ///< The instance's number, or empty.
};

/// The Flatpak instance process `pid` runs in: from its cgroup (the systemd
/// scope app-flatpak-<app>-<instance>.scope), else from the sandbox's
/// /.flatpak-info. `procRoot` is /proc (tests give another).
FlatpakInstance flatpakOf(uint pid, const QString &procRoot = QStringLiteral("/proc"));
/// The name of the program process `pid` runs (its executable's file name,
/// else its comm), or empty.
QString processNameOf(uint pid, const QString &procRoot = QStringLiteral("/proc"));

struct PlayerIdentity {
    QString busName; ///< org.mpris.MediaPlayer2.…
    uint pid = 0; ///< The bus name's owner.
    QString desktopEntry;
    FlatpakInstance flatpak; ///< Of the owner.
    QString desktopEntryWmClass; ///< startupWmClassOf(desktopEntry), or empty.
};

struct WindowIdentity {
    uint pid = 0;
    QString appId; ///< libtaskmanager's AppId: the desktop id, else the app_id.
    QString desktopId; ///< From its launcher URL, or empty.
    QString appName;
    FlatpakInstance flatpak; ///< Of its process.
    QString processName; ///< processNameOf() its process.
};

/// "pid", "flatpak instance", "desktop entry", "flatpak app" or "bus name":
/// the rule by which `player` plays in `window`; empty when none holds.
QString playerMatch(const PlayerIdentity &player, const WindowIdentity &window);

/// The StartupWMClass of the desktop file `desktopEntry` names (with or
/// without ".desktop"), from the first of `dirs` that has it; empty when none
/// has it or it sets none. `dirs` defaults to the applications folders.
QString startupWmClassOf(const QString &desktopEntry, const QStringList &dirs = {});

/// An application id as compared: lower case, without ".desktop".
QString normalizedAppId(const QString &id);
/// The desktop id in a launcher URL ("applications:foo.desktop", a path to
/// a .desktop file), without ".desktop"; empty when there is none.
QString desktopIdOfLauncher(const QString &url);
