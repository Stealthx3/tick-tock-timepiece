# Artbook walk: The Timepiece (2026-12-04, second close-out 2026-12-11)

Release 1 plan task 7.5. Plates `ct-*` (artbook mockups-v2) against renderer snapshots in Ember on the Dell, with the icons of tick-tock-themes#60. Motion against the studies (shown timings are double the authored ones).

## Plates

| Plate | Verdict | Notes |
|---|---|---|
| ct-states | fixed (PR 101, PR 111) | Idle, hover rim, press face, hidden hour hand, amber hub dot and tooltip match. The clock's drop shadow is drawn (PR 101). The tip stays on screen at side placements (TP-14). Its text is still the placeholder. |
| ct-faces | fixed | Amber hub dot; detailed date moved clear of the 6; digital gained "SAT 28" and a thicker minute arc; wide digital: amber day over the date and the minute bar. Tick weights and numeral sizes stay placeholders. |
| ct-anatomy | matches (decided) | Band and core draw the artbook's icons; the recall count is a badge. The core is a round-ended pill, not the plate's flatter shape: decided by the maintainer, 30 Nov and again 5 Dec (kept round). The band ends are round (a semicircle), like the core's: the maintainer's decision of 2026-12-12 (PR 145), over the plates. Ticks run the whole inner edge. |
| ct-desk | matches | Centered split, clock in the middle. |
| ct-place | matches | Ten placements, order mirrored at the far ends. |
| ct-open | still differs (fixture) | Fan from the clock with the name on a plate past the apex. In the test with no tick-tock-home the placeholder menu has no icons and clips long labels ("Cont…"); with the real home menu the icons come from it (e2e `home` passes, but its snapshot is taken after the pie closes, so not compared by eye: hand check). |
| ct-status | fixed (PR 86) | A fan from the band has the hub titled "Status" with the date; band pies now draw above The Timepiece, so the hub text is readable. |
| ct-config | matches (rule over plate) | From the clock the Tray fan is hubless (rule 4.2); from the tray band it has a "Tray / Settings" hub. Seven slices by later decisions. |
| ct-trayapps | fixed (PR 86) | The app pie sits above The Timepiece and its hub ("Test tray / Needs attention") is readable. |
| ct-dodge | matches | Slides along the edge to the free corner. |
| rule 4.22 | done | The bead is the clock at 75 % of its size, shrinking in the same transition as the fold; hovering brings back full opacity, not size. |
| rule 4.23 | done | A flick carries the bead on, slowing evenly, to the nearest edge, on screen. Threshold and friction are placeholders. |
| ct-bead | decided (rule 4.18) | Faint clock bead and drag match; hover does not bloom the Timepiece: rule 4.18 says it stays faint until hovered and a click opens it, so the rule wins over the plate. |
| rules 4.18 and 4.22, the bead's face and shape | decided (the maintainer, 2026-12-16) | Every face folds into its own bead at 75 %, reduced to what is readable there, instead of one minimal bead. Wide digital's bead is a capsule along its edge: this replaces "the bead is round" for that face only. It is 75 % across but only as long as its time needs, an exception to rule 4.22's length. |
| ct-faces, wide digital on a side edge | decided (the maintainer, 2026-12-16) | It stands as a capsule along the edge, upright text stacked: hours over minutes, the minutes bar, the day in amber, the date. No plate draws it; the spacing is a placeholder. |
| ct-sliver | matches | Thin line on its edge with amber marks. |
| ct-behind | matches | Unmapped behind fullscreen (tested by e2e behind). |
| ct-phone, ct-tray-phone | not in release 1 | Phone form factor. |
| ct-tablet, ct-tray-tablet | not in release 1 | Tablet form factor. |
| ct-tv, ct-tray-tv | not in release 1 | TV form factor. |
| ct-watch, ct-tray-watch | not in release 1 | Watch form factor. |
| ct-xr, ct-tray-xr | not in release 1 | XR form factor. |

## Motion

| Motion | Study (shown) | Ours | Verdict |
|---|---|---|---|
| Fan bloom and close | 280 / 220 ms | pie engine | engine |
| Aim hand follows the pointer; hands swing back | 400 ms | 400 ms (handMs) | matches |
| Dodge: slide to a free placement | 600 ms | 600 ms, InOutCubic | matches |
| Dodge: turn a corner (only the pills rotate) | 600 ms slide, then 680 ms turn | the same | fixed |
| Return to the default spot | 1280 ms | 1280 ms | matches |
| Fold into the bead | 320 ms | 320 ms | matches |
| Bead drag settles on the edge | 320 ms | 320 ms | fixed |
| Open the bead | 600 ms | 600 ms | matches |
| Fold back into the bead after the wait | 760 ms | 760 ms | fixed |
| Sliver fold | 400 ms | 400 ms | matches |
| Drag glide into a placement | 280 ms (artbook 5.13) | 280 ms | matches |
| Tray peek fade | 280 ms (artbook 5.13) | 280 ms | matches |
| Tray icon hover outline | 240 ms | added, 240 ms | fixed |
| Back bead orbits out of the status pie | 440 ms | pie engine / controls | engine |

## Routed and open

- **Themes:** night light and Bluetooth-off glyphs (not in the artbook; themes open points); label clipping in narrow slices (themes open point 21).
- **Decided (maintainer):** where a rule and a plate differ the rule wins, else the plate: fans from a band have a titled hub; pies from the clock stay hubless (rule 4.2).
- **Pie engine and themes:** a fan's hub text in the visible half above the apex (pie-engine#56).

## Close-out (phase 7.5, 2026-12-06)

Re-checked on main of 2026-12-06 with nested snapshots on the Dell. Two rows fixed (ct-status, ct-trayapps), two decided (ct-anatomy, ct-bead), two still differ (ct-states shadow, ct-open fixture).

## Close-out, second pass (phase 7.5, 2026-12-11)

The rows the audit of 2026-12-06 touched, rechecked on today's main. Snapshots were taken in a nested KWin on the Dell at 1366x768 (Ember, software GL), at bottom-right, left-top and bottom-center, with a test tray app asking for attention.

| Row | Audit | Verdict | Seen |
|---|---|---|---|
| ct-anatomy, band tips | TP-01, LW-06 | decided (2026-12-12, PR 145): round ends | The end is a semicircle; fill on whole pixels, rim inset. Measured round and anti-aliased by e2e `bandedges` at five placements and three zooms (`docs/frames/round-band-ends.png`) |
| ct-states, shadow and tip | TP-14 | fixed (PR 101, PR 111) | Shadow under the clock; at left-top the tip sits right of the clock, on screen |
| ct-status in a corner | LW-11, LW-12 | fixed (PR 107, PR 135, PR 108) | The status fan from the band at bottom-right is the edge's half fan, whole on screen, its hub "Status" readable |
| ct-config in a corner (the Timepiece pie) | LW-11 | decided (design question 28, 2026-12-10: the quarter fan wins) | Seven slices in a quarter at bottom-right; the icons are small (about 8 px) beside the submenu chevrons. That is the engine's slice content at 13° (pie-engine, follow-up) |
| ct-open in a corner (home) | LW-11 | decided (question 28) | Eight slices in a quarter; the placeholder home menu (no tick-tock-home in the test) has no icons, so long labels clip as before |
| Timepiece pie submenus | LW-70 | fixed (PR 122, PR 136, PR 137) | The Notifications ring opens as a whole pie clear of the band and clock. Its parent node's label is cut by the screen edge (LW-08, pie engine) |
| Notifications ring (rule 4.15) | TP-20 | decided (the maintainer, 2026-12-04; artbook ed. 5.17 says the same) | Do not disturb (a flip), Hide delay (a dial), Notification settings… The shell's `artbook-rules.md` copy is the old text (TP-20 draft, integration) |
| ct-trayapps in a corner | LW-13 | fixed (PR 109): a right-click on an app's slice opens its own menu | Three slices keep the quarter. The hub is titled but its text clips to "Test…", and its disc runs past the bottom edge (pie engine's hub in a corner fan, follow-up) |
| ct-sliver | TP-19 | fixed (PR 118) | An amber mark for the app asking for attention as well as the clock's; a swipe in with a finger brings it back (renderer test; hand on a touch screen) |
| ct-bead | LW-45, LW-77 | decided (question 26, PR 129) | Over a maximized window the bead sits in the nearest bottom corner; a right-click opens the Timepiece pie |
| ct-behind | TP-21 | decided (PR 128) | Behind only while the fullscreen window is on top (core `outofway`, e2e `behind`) |

Still differs, none blocking: the placeholder tip text (ct-states), the small icons in the Timepiece pie's corner quarter, and the tray app hub's clipped title in a corner. The last two are the pie engine's to fit.
