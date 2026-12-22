<!-- SPDX-FileCopyrightText: Tick-Tock contributors -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# 2026-12-22: two nightly failures on KDE neon unstable (branch fix/nightly-neon)

Two tests have failed in the nightly (KDE neon unstable) since at least 2026-12-16: `e2e.flatpakplayer` (`sliver-by-desktop-entry` got the bead) and `e2e.a11y` (`atspi-surface`, `press-opens-home`, `atspi-icon-added`, `atspi-icon-removed`).

## flatpakplayer: a change coming in Plasma 6.9

**Cause.** The window plays media "by desktop entry" when the player's `DesktopEntry` is the window's desktop id. The test's window has the app_id `fake-player-window`, which only its desktop file's `StartupWMClass` names. Up to Plasma 6.8, libtaskmanager matched a Wayland window's app_id against `StartupWMClass`, so the window's AppId was the desktop id `org.ticktock.FakePlayer`. plasma-workspace's master rewrote that mapping on 2026-11-11 ("libtaskmanager: Rewrite desktop file mapping to be more precise", 47b52acb95): `StartupWMClass` is now compared with the window's resource name and class, which KWin publishes only for X11 windows. A Wayland window whose app_id is not its desktop file's name now keeps its raw app_id, and the sliver never came. Passes on Plasma 6.8.4 (Arch); fails on neon unstable, also locally.

Real apps hit by this: a Wayland app whose app_id appears only as its desktop file's `StartupWMClass`, with its player in another process. A player in a Flatpak instance still matched by its instance; a player in the window's own process by its pid.

**Done.** The Timepiece no longer depends on libtaskmanager for this. When a player's `DesktopEntry` arrives, `startupWmClassOf()` reads that one desktop file (the first applications folder that has it) and keeps its `StartupWMClass`; `playerMatch()` counts it as "desktop entry" when it is the window's app id (case aside). Works the same on 6.8, where the window already has the desktop id.

## a11y: an environment difference

**Cause.** `atspi-surface.py` compared at-spi2-core's role names with the role a check names. For the push-button role at-spi2-core 2.52 (Ubuntu 24.04, KDE neon's base) says "push button", 2.60 and later "button". Every button check failed, and the press found nothing to press. Worse, an `--absent 'button:…'` check by name passed whatever the tree held.

**Done.** The walk compares `get_role()` (the `Atspi.Role` value): a ROLE is the role's own name or "button" for `PUSH_BUTTON`; an unknown name exits 2. The tree is printed with at-spi2-core's names, as before.

## Tests

- `host.player-match`: `desktopEntryByStartupWmClass` (the rule; without the class, or with another app's, no match) and `startupWmClassReading` (with or without ".desktop", none set, only in an action group, missing, a path, the first folder wins).
- In the whole shell with this branch, headless KWin in local containers: `e2e.flatpakplayer`, `e2e.a11y` and `host.player-match` pass on KDE neon unstable (plasma-workspace of 2026-12-20, KWin of 2026-12-21) and on Arch (Plasma 6.8.4, Qt 6.12.1).
- `e2e.flatpakplayer` itself is unchanged (a comment only): without the product change it fails on neon as in the nightly.
- `e2e.a11y` still fails when the product is broken, on both: with the clock's role made `Accessible.StaticText`, `atspi-surface` and `press-opens-home` fail; an `--absent 'button:Battery'` while the Battery button is shown fails `atspi-icon-removed` (by name, on neon, it passed).

## Open points

- Whether plasma-workspace's change was meant to drop `StartupWMClass` for Wayland windows is for KDE; nothing was filed. By the same code, Plasma 6.9's task manager would show such windows without their desktop file's name and icon.
