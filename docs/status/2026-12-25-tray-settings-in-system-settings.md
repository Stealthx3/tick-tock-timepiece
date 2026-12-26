# The Tray settings are a page of System Settings (2026-12-25, branch `feat/tray-settings-in-system-settings`)

Settings fold, phase 5 (the maintainer's answer 8 of 2026-12-25): the Tray settings window becomes the Tray apps sub-page of System Settings → Workspace → Timepiece (`kcm_ticktock_timepiece`, in tick-tock-themes). This is the Timepiece side. **Visible:** Configure… in the Timepiece pie no longer opens a window.

## Done

- **D-Bus, read only, for the page** (`docs/dbus.md` has the formats): `TrayApps() -> s` (JSON array of `{key, label, icon, running, status, defaultVisibility, defaultSource}`; the last two say what an app with no setting of its own shows as and why, the strings the old "Shows" box worded: hardware status glyphs `status:<id>` first, then running tray apps, then apps with kept settings) and `Screens() -> as` (connected output names). The list is `Timepiece.trayAppList` in QML, the old window's list moved there.
- **Live:** a change to `[Timepiece][TrayApps]` or one app's group in it, made by another process with `KConfig::Notify`, is applied at once (the existing `ticktockrc` watcher; only a changed value is set). The Timepiece no longer writes these keys at all: the old save-everything routine (`saveTraySettings`) is gone, which would otherwise have written over the page's changes.
- **Configure…** runs `systemsettings --args tray-apps kcm_ticktock_timepiece`, else `kcmshell6 --args tray-apps kcm_ticktock_timepiece`. In the Arch image (Plasma 6.8) both programs list `--args <arguments>` ("Space separated arguments for the module"); it is one value, given before the module name.
- **Removed:** the Tray settings window (`TimepieceSurface.qml`), `TraySettings.qml`, the D-Bus property `TraySettingsOpen`, and the renderer tests of the window's controls (`scheduleInTwelveHours`, `settingsBoxesAreReadable`, the window half of `trayScheduleAndScreens`). `TraySettings` (read-only text) stays for the e2e cases that read the loaded settings.
- **Notifications slice** in the Timepiece pie opens Plasma's `kcm_notifications` (Tick-Tock Notifications sits beside it in Apps & Windows), not `kcm_ticktock_notifications`.
- **Tests:** renderer `trayAppsAndConfigure` (the list's order and fields, Configure… raises the request, the rules for an app's visibility) replaces `traySettingsWindow`; `trayScheduleAndScreens` keeps the schedule and screens rules; the hardware-glyph case checks `trayAppList` and `statusDefault`. e2e: `traypie` checks the program that Configure… starts (stand-ins for `systemsettings` and `kcmshell6` record their arguments); `trayrules` changes `Screens` from outside while running and checks it is applied, and that `TrayApps` lists the app.

## Next

- tick-tock-themes' Tray apps sub-page (the wording the old window had for an inherited choice, such as "Shown (Plasma's tray)", moves there; the Timepiece still exposes the same sources: `Timepiece.trayDefault`, `statusDefault`).
- The page writes the keys itself, in `ticktockrc`, with Notify.

## Open points

- `Screens()` lists only connected outputs; the page adds kept names of outputs not connected now from the settings it reads.
- A write without Notify is not seen until restart (as for every other `ticktockrc` key).

Interface needs: tick-tock-themes' page uses `TrayApps`, `Screens` and the stored formats in `docs/dbus.md`.

## Tests run (2026-12-25)

- Plasma-only podman build (Arch, Plasma 6.8): all 27 ctest cases pass.
- Whole-shell build (tick-tock-shell main with this checkout in place of the pin; renderer and host targets), as root-less podman with the render node: `renderer.timepiece`, `renderer.text-inside-125`, `renderer.settings-breeze`, `e2e.peek`, `e2e.trayrules` (with the new live case), `e2e.traypie` pass. `e2e.show` fails two checks (`controls-speed-from-ticktockrc`, `controls-keep-their-speed`) with and without this change: not this PR's.
- Before picture of the old window: `Planning phase/Settings-fold-2026-12-25/p5-tray-window-before.png` (from the renderer test's snapshot).
