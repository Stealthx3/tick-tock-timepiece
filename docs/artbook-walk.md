# Artbook walk: The Timepiece (2026-12-04)

Release 1 plan task 7.5. Plates `ct-*` (artbook mockups-v2) against renderer snapshots in Ember on the Dell, with the icons of tick-tock-themes#60. Motion against the studies (shown timings are double the authored ones).

## Plates

| Plate | Verdict | Notes |
|---|---|---|
| ct-states | differs | Idle, hover rim, press face and the hidden hour hand match. Amber hub dot added. Missing: the hover tooltip "Home pie · Meta opens it at the pointer". The clock’s drop shadow is not drawn. |
| ct-faces | fixed | Amber hub dot; detailed date moved clear of the 6; digital gained "SAT 28" and a thicker minute arc; wide digital: amber day over the date and the minute bar. Tick weights and numeral sizes stay placeholders. |
| ct-anatomy | fixed / differs | Band and core now draw the artbook’s icons (tt-<key>, themes#60); the recall count is a badge. Battery, VPN, brightness, offline and microphone use themes’ next icon set; night light and Bluetooth off have no artbook glyph (themes open points). Plate’s core is flatter on its band side; ours is a rounded pill. |
| ct-desk | matches | Centered split, clock in the middle. |
| ct-place | matches | Ten placements, order mirrored at the far ends. |
| ct-open | differs | Fan from the clock with the name on a plate past the apex. Slice icons come from tick-tock-home’s menu (the placeholder menu here has none). The engine’s fan clips long labels where an icon is missing. |
| ct-status | differs: needs decision | Plate draws a hub with "Status" and the date; we draw the fan hubless (former open point 9) with a name plate. Slice icons now tt-<key>; night light and Bluetooth off have no artbook glyph. |
| ct-config | differs: needs decision | Same hub question ("Tray / Settings"). Slice icons added. Plate shows five slices; we have seven (Move, Size, Notifications and Configure… are later decisions). The dashed placement outlines show while dragging, not with the pie open. |
| ct-trayapps | differs | The app pie’s hub (app name and status) sits under the clock and core, so it cannot be read; the plate raises the fan above The Timepiece. Follow-up in this project. |
| ct-dodge | matches | Slides along the edge to the free corner. |
| ct-bead | differs | Faint clock bead and drag match; hovering does not bloom the full Timepiece out of the bead (a click does). |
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
| Dodge: turn a corner (only the pills rotate) | 680 ms | slides 600 ms, no rotation | differs |
| Return to the default spot | 1280 ms | 1280 ms | matches |
| Fold into the bead | 320 ms | 320 ms | matches |
| Bead drag settles on the edge | 320 ms | 600 ms | differs |
| Open the bead | 600 ms | 600 ms | matches |
| Fold back into the bead after the wait | 760 ms | 320 ms | differs |
| Sliver fold | 400 ms | 400 ms | matches |
| Drag glide into a placement | 280 ms (artbook 5.13) | 280 ms | matches |
| Tray peek fade | 280 ms (artbook 5.13) | 280 ms | matches |
| Tray icon hover outline | 240 ms | added, 240 ms | fixed |
| Back bead orbits out of the status pie | 440 ms | pie engine / controls | engine |

## Routed and open

- **Themes:** night light and Bluetooth-off glyphs (not in the artbook; themes open points); label clipping in narrow slices (themes open point 21).
- **Decision:** do the status and Tray fans have a hub with a title (plates ct-status, ct-config), or stay hubless with the name plate?
- **This project, next:** the tray app pie's hub hidden under The Timepiece; bead drag settle and re-bead timings; the hover tooltip; hover bloom out of the bead.
