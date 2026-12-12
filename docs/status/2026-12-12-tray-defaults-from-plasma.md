# Tray apps default to Plasma's system tray settings (2026-12-12, branch `fix/tray-defaults-from-plasma`)

Release 1 blocker from the maintainer's workstation test of the pins round 25 .deb: "none of the apps I have in my tray in standard plasma-desktop were present in the bands of tick-tock. We need it to default to the same settings present in the KDE system tray when available."

- Every tray app with no Tick-Tock setting used to default to "When it needs attention", so the bands started empty.
- Now such an app takes its visibility from Plasma's system tray, matched on its StatusNotifierItem Id as Plasma does (core `trayVisibilityFromPlasma`):
  - in `shownItems`, or with `showAllItems=true`: Always;
  - in `hiddenItems`: When it needs attention;
  - in neither: Plasma's own rule, new as `TrayVisibility::WhenActive` (`active`): shown while Active or NeedsAttention, not while Passive. Shown wins over hidden, as in Plasma.
- The host reads it from `plasma-org.kde.plasma.desktop-appletsrc` in the config folder: the `[General]` group of each containment whose plugin is `org.kde.plasma.private.systemtray` (several trays combine: shown in any, hidden in any, show all in any). `PlasmaTray` (`src/host/plasmatray.h`) watches the file and its folder, so a change in Plasma's tray settings carries over live. Nothing is copied into `ticktockrc`. The app log says `Plasma's system tray: N shown, M hidden`.
- An explicit Tick-Tock setting (Configure…, Always show, Never) still wins. With no Plasma file, or no system tray in it, the default stays "When it needs attention".
- Configure… shows each app's inherited value. Plasma's own rule is not one of the choices, so the box reads "While active (Plasma's tray)" (**PLACEHOLDER wording**, for the shell settings list). A choice made there is kept, so that app stops following Plasma. With no Plasma settings, choosing "When it needs attention" still stores nothing, as before.
- Tests:
  - core `tray`: the mapping, on example lists;
  - host `plasma-tray`: a fixture appletsrc (`tests/data/plasma-appletsrc`), no file, no tray, several trays (combined in containment-number order: KConfig's `groupList()` has no set order, and the first CI run failed on it), and live changes written as Plasma writes them (a rename);
  - renderer `trayDefaultsFromPlasma` and `traySettingsWindow`;
  - new e2e `plasmatray`: a passive test app, hidden in Plasma, then shown, neither, show all and no file, each with Plasma's file rewritten while The Timepiece runs.
  - D-Bus test property `BandTray` (the tray apps in the bands).

## Open points

- **Schedule:** outside an app's schedule ranges (decision 40), its visibility is still the shell settings list's default, "When it needs attention", not Plasma's. Say if Plasma's should apply there too.
- **The Plasma rule's wording** in Configure…: placeholder, for the shell settings list.
- Plasma's `extraItems` (its own applets, such as battery and volume) are not tray apps here: The Timepiece's status glyphs cover them.

## Interface needs

- None. `TrayVisibility` gains `WhenActive` (`active`); `ticktockrc` is unchanged.
