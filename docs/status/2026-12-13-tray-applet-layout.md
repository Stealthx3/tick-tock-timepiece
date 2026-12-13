# Tray apps show by default, and Plasma's tray settings are read from its applet (2026-12-13, branch `fix/tray-applet-layout`)

## Done

- Release blocker from the maintainer's workstation (0.1.0~20261213, Plasma 6.6.7): "My non-system tray apps are still not showing in the band." The journal said `Plasma's system tray: none`.
- Cause: PlasmaTray (PR 146) read the lists only from a containment with plugin `org.kde.plasma.private.systemtray`. On Plasma 6.6 there is none: the system tray is an applet (`org.kde.plasma.systemtray`) in the panel's containment, and its `shownItems` and `hiddenItems` sit in that applet's own `[Containments][N][Applets][M][General]`. So every tray app with no Tick-Tock setting fell back to "When it needs attention".
- `PlasmaTray::read` now reads, in numeric order:
  - system tray containments (`[Containments][N][General]`);
  - system tray applets with lists of their own (`[…][Applets][M][General]`), or with none yet, where Plasma's rule applies to every app;
  - a containment that an applet names in `SystrayContainmentId`, whatever that containment's plugin says.
- The lists combine as before. An applet that names its containment and has no lists of its own (the older layout) adds nothing.
- Logged: `Plasma's system tray: shown 4, hidden 4 (applet 370)` (with `, all shown` when it is set), naming where the lists came from.
- **New defaults** (the maintainer, 2026-12-13: "Use the settings for what shows in the KDE system tray widget as a guide for the default settings on what shows when in the band tray. Also, by default all tray apps should show unless configured otherwise", and "all non-system tray apps I mean"). A tray item with no Tick-Tock setting takes (core `trayDefaultFor`):
  - named in Plasma's `shownItems`, or Plasma shows all items: Always;
  - named in Plasma's `hiddenItems`: When it needs attention, as Plasma keeps it in its expander;
  - otherwise, an **app** (StatusNotifierItem Category ApplicationStatus or Communications, or none): Always, with or without a Plasma tray;
  - otherwise, a **system item** (SystemServices, Hardware): today's rules, which are Plasma's own rule (while active) under a Plasma tray, else the shell settings list's default (when it needs attention).
  - An explicit Tick-Tock setting still wins.
- **Configure…** picks no choice for an app with no setting of its own, and its box says what applies: "Shown (Plasma's tray)", "Hidden (Plasma's tray)", "Shown (default)", or for a system item "While active (Plasma's tray)" or "When it needs attention (default)". A choice made there is kept as made, even when it equals the default.
- Tests:
  - core `tray`: the app and system rules, with and without Plasma's tray, and show all;
  - renderer `trayDefaultsFromPlasma` and `traySettingsWindow`: apps and a system item in the bands, and the box's wording for each source. `trayVisibility` now tests Always show on a passive system item, since an app shows anyway;
  - e2e `tray`: after a click ends its attention, the test app stays in the band (it used to leave);
  - host `plasma-tray`: a new fixture copied from the workstation's layout (`tests/data/plasma-appletsrc-applet`: the applet in panel 365 with its lists, no tray containment) beside the old one. Also an applet never configured, an applet naming its containment, both layouts in one file, and an applet of another kind.
  - e2e `plasmatray`: a passive test app. In the applet layout it is hidden, then shown, then shows in neither list, then with show all. In the containment layout it is hidden, then shown. It shows with no Plasma file. Then the same item as SystemServices: absent in neither list while passive, shown when Plasma lists it, absent with no Plasma file. Each change is read live, and the log is checked for both layouts.

## Open points

- The schedule's fallback outside its ranges is still the shell settings list's default (When it needs attention), not the new app default.
- The hardware-backed status glyphs (Bluetooth, Wi-Fi, battery, volume shown whenever the hardware exists) follow in a separate PR.

## Interface needs

- None.
