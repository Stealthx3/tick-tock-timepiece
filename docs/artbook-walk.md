# Artbook walk: The Timepiece (2026-12-04)

Release 1 plan task 7.5. Plates `ct-*` (artbook mockups-v2) against renderer snapshots in Ember on the Dell, with the icons of tick-tock-themes#60. Motion against the studies (shown timings are double the authored ones).

## Plates

| Plate | Verdict | Notes |
|---|---|---|
| ct-states | still differs | Idle, hover rim, press face, hidden hour hand, amber hub dot and tooltip match. The clock's drop shadow is still not drawn (needs a shadow effect; small, not done: say if it is wanted). |
| ct-faces | fixed | Amber hub dot; detailed date moved clear of the 6; digital gained "SAT 28" and a thicker minute arc; wide digital: amber day over the date and the minute bar. Tick weights and numeral sizes stay placeholders. |
| ct-anatomy | matches (decided) | Band and core draw the artbook's icons; the recall count is a badge. The core is a round-ended pill, not the plate's flatter shape: decided by the maintainer, 30 Nov and again 5 Dec (kept round). Band ends are chamfered and ticks run the whole inner edge (PR 95). |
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
