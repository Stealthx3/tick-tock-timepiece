# 2026-12-23 · Display list on a held Brightness (feat/display-layout)

**Status:** ready for review. Missing tools line 14 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22). Batch 6 of the missing tools.

## What it does

- **Holding Brightness** in the status pie opens a Display list in the status pie's place, as holding Wi-Fi opens its networks (decision 31). Back returns to the status pie. A click still opens the brightness dial. The hold opens it only when there is something to choose: two screens or more, or a built-in screen that turns by itself.
- **The list:**
  - Extend, Mirror, This screen only, Other screen only, as Plasma's Meta+P offers them. The one in use is checked (a radio group).
  - Rotation lock, on a convertible's built-in screen (its second line On or Off).
  - Display settings… (`kcm_kscreen`).
  - Ember's own icons: `tt-extend`, `tt-mirror`, `tt-onlythis`, `tt-otherscreen`, `tt-rotatelock`.
- `src/host/displaylayout.{h,cpp}`: libkscreen, Plasma's own library, as System Settings' Display page uses it. Built when `KF6Screen` is found; without it, holding Brightness opens nothing.
  - Extend: every screen on, side by side in their order.
  - Mirror: every screen on, showing the primary's (KScreen's replication source).
  - One screen: the primary alone, or the first other one alone, made primary.
  - Rotation lock: auto-rotation off (KScreen's policy Never), and back to the policy it had.
  - The layout arithmetic is a pure function, `Displays::arrange` and `Displays::current`.
- Wording is PLACEHOLDER.

## Tests

- `host.display-layout`: Extend's positions and order; Mirror's replication; one screen either way (the other made primary); unknown modes and a single screen; which layout the screens are in.
- `renderer.timepiece` `displayListOnBrightness`: a held Brightness opens the list with the current layout checked; choosing Mirror; no list with one screen and no sensor. It saves the picture.
- Both pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

## Open points

- **Not tried on real screens:** applying a layout to two real screens. The libkscreen calls are not run by the tests. A hand check on the Dell with an external monitor, and the Fedora lab VM's two virtual outputs, is open.
- "This screen" is the primary screen, not necessarily the one the Timepiece is on: they are the same today (open point 15, the Timepiece on the primary).
