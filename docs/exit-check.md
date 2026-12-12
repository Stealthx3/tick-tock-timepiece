<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->
# Exit check: The Timepiece (second pass, 2026-12-11)

Plan section 5.6, "Done when": dodge, bead, sliver and behind-fullscreen all match their plates (pp. 94 to 97) on a real multi-window desktop. "Check first": that the window-management protocol reports enough to drive them.

Second pass after the audit of 2026-12-06 and its fix pass (#103 to #143). Run on the Dell, nested (`kwin_wayland --virtual`), with today's main (3e6074e) against the Dell's live build of the other components (pie engine 3d948ba), under `flock -o ~/tt-work/.dell.lock` with `ctest --no-tests=error`: 39 of 39 pass, 22 of them e2e cases. `docs/artbook-walk.md` has the plates. The first pass (2026-12-06) is in git history.

Verdicts: **pass**, **fail: why**, **hand: steps**, **not yet: why**.

| # | Check | Verdict | Proof |
|---|---|---|---|
| 1 | The protocol reports enough for dodge, sliver and behind (geometry, maximized, fullscreen, minimized, stacking, media) | pass | e2e `dodge`, `bead`, `sliver`, `behind` drive real windows through libtaskmanager; `covering` for dialogs and skip-taskbar windows. Stacking now also decides behind (TP-21) |
| 2 | Dodge matches p. 94: slides to the nearest free placement, a second window sends it further, returns when clear | pass | e2e `dodge`; ct-dodge matches (artbook-walk) |
| 3 | Bead matches p. 95 and rules 4.18, 4.22, 4.23: faint at 75 % size, click opens, folds back, drag and flick | pass; plate differs on purpose | e2e `bead`, renderer `flickTheBead`; rule 4.18 wins over ct-bead's hover bloom. Since the audit: over a maximized or fullscreen window a bead not dragged by the person goes to the nearest bottom corner (LW-77, #129, the maintainer's decision); a right-click on the bead opens the Timepiece pie (LW-45, #118) |
| 4 | Sliver matches p. 96 and rule 4.19: thin line with amber marks, a push into the edge or a swipe in from it brings it back, leaves with the pointer | pass (swipe with a finger: hand) | e2e `sliver`; renderer `sliverAttentionAndSwipe`: an app asking for attention gets its own amber mark, and a touch drag in from the edge reveals it (TP-19, #118) |
| 5 | Behind fullscreen matches p. 97 (rule 4.20): unmapped while a fullscreen or borderless fullscreen window is on top, back when windowed or when another window comes over it; the tray peek above it | pass (peek on real hardware: hand) | e2e `behind`, core `outofway` (TP-21, #128: only while the fullscreen window is on top, the maintainer's decision); renderer peek test |
| 6 | The same on a real multi-window desktop | hand: on the Dell's real session open three windows, drag one over The Timepiece (it dodges), maximize one (the bead goes to the nearest bottom corner), play music in a maximized window (sliver), start a video fullscreen (it disappears, the peek shows on a tray attention), Alt-Tab to another window over the video (it comes back) |
| 7 | Show desktop keeps it | pass | e2e `behind` (show desktop block) |
| 8 | The clock and its five faces (minimal, classic, detailed, digital, wide digital) | pass; tick weights and numeral sizes are placeholders | renderer tests; the drop shadow is drawn (#101); the second hand runs from the start (TP-26, #111); the hand's amber is the theme's `accentFill` (TP-24, #134) |
| 9 | Ten placements | pass | `placement_test`, e2e `show`, `dodge`, `traypie` (Move's reel); ct-place matches |
| 10 | The core (recall, overview) and the bands, status glyphs with live values, order setting, size setting | pass (overview: hand) | renderer tests (`bandsOutliveIconChanges`, `iconsKeptByKey`), `bandiconmodel`, e2e `show` (also settings written with no notification, #141), `bandedges` (tips anti-aliased, edges on whole pixels, TP-01); hand: with tick-tock-windows installed the overview button opens the overview |
| 11 | The status pie, tray app pies, the Timepiece pie | pass | e2e `statuspie`, `tray`, `traypie`, `trayband` (TP-02), `statuskey` (TP-15); renderer `cornerBandFanIsAHalfFan` (LW-11), `timepiecePieSubmenusClearOfTheTimepiece` (LW-70), `dimsRecordedUnderThePieId` (LW-40, #143). A click on a band opens its fan and chooses nothing (LW-12); a right-click on a tray app's slice opens its own menu (LW-13) |
| 12 | The clock opens home's pie (tick-tock-home's menu) | pass | e2e `home`; a click on a pie's hub opens the home pie (LW-14, #121) |
| 13 | A crash brings it back | pass | e2e `crash` (with timepiece-no-core, table#114): back in 2.1 s on the same placement, a click then opens the home pie; restarts 2 and 3 come back, the fourth crash stays down ("not restarting again"); no core, no coredump entry |
| 14 | Accessible roles, names and values | pass | e2e `a11y`: roles, names and values of the clock, core and bands; a press through the bus opens the home pie (TP-15); an icon added by Always show is on the bus by name and a removed one is gone (#140); the status pie and the Notifications ring are named popup menus of named menu items |
| 15 | Plates ct-* | differs where listed | `docs/artbook-walk.md`, close-out of 2026-12-11 |
| 16 | Plasma 6.6 LTS and the current release | not yet: the Dell runs the current release only. The last 6.6 LTS run (lab `ubuntu-plasma`, 2026-11-30) passed; integration's release build in that image (plan 7.4) is the next one | |

Open for the maintainer's sheet: rows 4 (a swipe in from the sliver's edge with a finger, where a touch screen is at hand), 5 (peek), 6 and 10 (overview), a look at the band tips and the clock's shadow on the real GPU, and the audio steps in the audit's "Audio walk".
