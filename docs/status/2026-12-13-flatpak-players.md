# Flatpak players sliver their window (2026-12-13, branch `fix/flatpak-players`)

## Done

- From the maintainer's workstation: The Timepiece did not sliver while a video played in a Flatpak player. The player's bus name belonged to its xdg-dbus-proxy, not to the window's process, so the process match could never hold. The window's app_id was the binary's name rather than the desktop id, so the DesktopEntry match failed too.
- A player now matches a window by the first of these rules that holds (`src/host/playermatch.h`):
  - **process**: the player and the window share a process;
  - **Flatpak instance**: both run in the same Flatpak instance, read from the process's systemd scope `app-flatpak-<app>-<instance>.scope`, which also holds the proxy, or else from the sandbox's `/.flatpak-info`;
  - **desktop entry**: the player's DesktopEntry is the window's AppId, its launcher's desktop id or its Flatpak app (case-insensitive, without ".desktop");
  - **Flatpak app**: the player's process belongs to the Flatpak app the window names;
  - **bus name**, as a last resort: the bus name's stem (`org.mpris.MediaPlayer2.<Stem>.…`) is the window's app id, app name or program name (the executable's), letters and digits only, case-insensitive ("IcefinPlayer" and "icefin-player").
- The log says why, once per change (category `org.ticktock.timepiece.media`): `window "<title>" app <id> pid <pid> (<program>) [desktop <id>] [flatpak <app>/<instance>]: plays media: <bus name> (by <rule>)`. A window that plays nothing is logged only while some player plays, with the players that are playing. `Players` (D-Bus, tests) shows each player's Flatpak instance.
- Tests:
  - the new host unit test `player-match`: each rule, the cgroup and `.flatpak-info` read from a fake `/proc`, launcher URLs, and windows that must not match;
  - the new e2e `flatpakplayer`: a player in another process than its window (`timepiece-test-window --player-only`). The maximized window slivers by the player's DesktopEntry against its desktop id while its app_id differs (a desktop file with StartupWMClass), then by the bus name's stem against its program's name, with no desktop file. A playing player for no window leaves the bead in place, and each reason is checked in the log.

## Open points

- The bus-name rule matches by name alone: another window of an app with the same name would count as playing too, as the DesktopEntry rule always did.
- Not tried against the real Flatpak player on the workstation; the next log there will show which rule matched.

## Interface needs

- None.
