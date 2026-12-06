<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->
# Exit check: The Timepiece (pre-run, 2026-12-06)

Plan section 5.6, "Done when": dodge, bead, sliver and behind-fullscreen all match their plates (pp. 94 to 97) on a real multi-window desktop. "Check first": that the window-management protocol reports enough to drive them. Run on the Dell, nested, with the build of main on 2026-12-06 (unit, renderer and e2e tests in `tests/`; `docs/artbook-walk.md` for plates).

Verdicts: **pass**, **fail: why**, **hand: steps**, **not yet: why**.

| # | Check | Verdict | Proof |
|---|---|---|---|
| 1 | The protocol reports enough for dodge, sliver and behind (geometry, maximized, fullscreen, minimized, stacking, media) | pass | e2e `dodge`, `bead`, `behind` drive real windows through libtaskmanager; `covering` for dialogs and skip-taskbar windows |
| 2 | Dodge matches p. 94: slides to the nearest free placement, a second window sends it further, returns when clear | pass (motion by walk) | e2e `dodge`; plate ct-dodge matches (artbook-walk) |
| 3 | Bead matches p. 95 and rules 4.18, 4.22, 4.23: faint at 75 % size, click opens, folds back, drag and flick | pass; plate differs on purpose | e2e `bead`, renderer `flickTheBead`; rule 4.18 wins over ct-bead's hover bloom |
| 4 | Sliver matches p. 96: thin line with amber marks, a push into the edge brings it back, leaves with the pointer | pass | e2e `sliver`; ct-sliver matches |
| 5 | Behind fullscreen matches p. 97 (rule 4.20): unmapped for fullscreen and borderless fullscreen, back when windowed; the tray peek above it | pass (peek: hand) | e2e `behind`; ct-behind matches |
| 6 | The same on a real multi-window desktop | hand: on the Dell's real session open three windows, drag one over the Timepiece (it dodges), maximize one (bead), play music in a maximized window (sliver), start a video fullscreen (it disappears, the peek shows on a tray attention) |
| 7 | Show desktop keeps it | pass | e2e `behind` (show desktop block) |
| 8 | The clock and its five faces (minimal, classic, detailed, digital, wide digital) | pass with plate differences listed in artbook-walk (shadow not drawn, tick weights placeholders) | renderer tests, ct-faces |
| 9 | Ten placements | pass | `placement_test`, e2e `show`, `dodge`; ct-place matches |
| 10 | The core (recall, overview) and the bands, status glyphs with live values, order setting, size setting | pass | renderer tests, e2e `show`; overview needs tick-tock-windows (hand: with it installed the button opens the overview) |
| 11 | The status pie, tray app pies, the Timepiece pie | pass | e2e `statuspie`, `tray`, `traypie` |
| 12 | The clock opens home's pie (tick-tock-home's menu) | pass | e2e `home` |
| 13 | A crash brings it back | pass | e2e `crash` (PR 96) |
| 14 | Accessible roles, names and values | pass | e2e `a11y` (PR 97) |
| 15 | Plates ct-* | differs where listed | `docs/artbook-walk.md`: ct-trayapps hub sits under the clock; ct-open clips long labels without icons |
| 16 | Plasma 6.6 LTS and the current release | not yet: the Dell is on one version | run the suite in the `ubuntu-plasma` lab image |

Open for the maintainer's sheet: rows 5 (peek), 6 and 10 (overview), and a look at the shapes against the plate on the real GPU.
