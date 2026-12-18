# Icons that cross the clock or arrive, and the hint on a click (2026-12-17, branch `feat/tray-motion-r33`)

The maintainer decided three open points of the motion studies on 2026-12-17 (round 33). The motion studies give no times for them, so each uses the times the tray already has for a leaving icon (motion study 5 of 2026-12-16), at the default speed, following the Timepiece's own speed. With effects off everything happens at once, as before.

## Done

| What | How |
|---|---|
| An icon has to go to the other side of the clock (centered, rule 4.8), because another left or came | It fades out where it was (240 ms), and fades in at its new place (240 ms) once the others have made room. It never slides across the clock. |
| An icon arrives | The others slide apart and the band gets longer (240 ms, in-out, as when they close a gap), and the new one fades in, in the gap (240 ms, from 120 ms on): a leave in reverse. |
| The clock is clicked (either button) while its hint shows | The hint goes at once, with no fade. Hovered again, it comes back after its 600 ms, fading in as before. |

- **What changes at once, as before (LW-35):** the layout, the input region and the footprint on D-Bus. Only the drawing follows.
- **An icon on its way across** is drawn over the pills, like one that leaves, and takes no clicks, hover or wheel until it is in its new place. Its item stays: it is not a new icon.
- **Another change meanwhile** goes on from where everything is drawn: one that crosses back fades in again from where it is and slides home.
- **Another edge, size or face, or no motion:** every icon that stays is fully shown at once (`bandsSettled`).
- An icon that crosses while one leaves: fade out 0 to 240 ms, the others close the gap 120 to 360 ms, it fades in 360 to 600 ms. While one arrives: the others make room 0 to 240 ms, it fades in 240 to 480 ms.

## Checked

- Renderer, new: `iconFadesAcrossTheClock` (one leaves, one arrives, at the bottom and the top), `iconArrivesInAGap` (both bottom corners, a side edge, centered), `hintGoesAtOnceOnClick`. All three fail on main.
- Renderer, changed: `iconLeaves` and `iconsCrossTheClock` let the icon that crosses fade; the others still stay fully shown, with their items.

## Open points, for the motion studies

- No study gives times for these three; they reuse the leave's times. The study could set them.

## Interface needs

- None.
