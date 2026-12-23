# 2026-12-23 · Accessibility ring in the Timepiece pie (feat/accessibility-ring)

**Status:** ready for review. Missing tools line 19 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22): "a new ring in the Timepiece pie, like Notifications". Batch 9 of the missing tools.

## What it does

- **The Timepiece pie** has eight slices now: Move, Size, Clock face, Always show, Order, Notifications, Accessibility, Configure…. Accessibility is the new one, before Configure… (rule 4.15 named seven; the table added this one).
- **The ring:** Screen reader, Zoom, Invert colors and Sticky keys as flips, then Accessibility settings… (`kcm_access`). Each is switched the way System Settings' Accessibility page switches it:
  - Screen reader: kded's `/modules/screenreader` (`enabled`, `setEnabled`), which starts Orca.
  - Zoom and Invert colors: KWin's `zoom` and `invert` effects, loaded or unloaded at once (`/Effects`) and kept in `kwinrc` `[Plugins]`.
  - Sticky keys: `kaccessrc` `[Keyboard] StickyKeys`, for kaccess.
  - Each follows its setting when it changes elsewhere.
- Without their bindings the flips are dimmed in their slots.
- Wording is PLACEHOLDER. The slice's icon is Breeze's `preferences-desktop-accessibility`; Ember has none (icon thread).

## Tests

- `host.status-bindings` `accessibilitySwitches`, against stand-ins for kded's screen reader and KWin's effects, with `kwinrc` and `kaccessrc` in Qt's test folder: the screen reader, Zoom loaded, kept and unloaded, and sticky keys.
- `renderer.timepiece` `trayPie`: the eight slices; the ring's five, with a picture (its flips are dimmed there: that test gives the view no bindings).
- e2e `traypie`: the eight slices in a nested KWin.
- All pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

## Open points

- **Hand check on the Dell:** Orca starting and stopping, Zoom (Meta+= after it is on), Invert colors, Sticky keys.
- **Invert colors:** Plasma's checkbox loads the effect, and in Plasma 6 the inversion then follows its shortcut (Meta+Ctrl+I). Whether loading alone inverts should be checked on the Dell; if not, the flip should also invoke the shortcut.
