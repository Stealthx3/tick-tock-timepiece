# An icon that leaves fades, and the clock's ring and hint fade (2026-12-16, branch `feat/leaving-icons`)

## Done

Studies 5 and 7 of the motion studies the maintainer approved on 2026-12-16. Times at the default speed; each follows the Timepiece's own speed. With effects off everything happens at once, as before.

| What | Time |
|---|---|
| An icon that leaves fades out where it was | 240 ms |
| The others close the gap, the band gets shorter | 240 ms, in-out, from 120 ms |
| The clock's ring under the pointer, in and out | 240 ms |
| The clock's hint, in and out (still after its 600 ms) | 240 ms |

- **What changes at once, as before (LW-35):** the layout, the input region and the footprint on D-Bus (`MoveMs` 0). Only the drawing follows.
- **While it leaves** an icon takes no clicks, hover or wheel and is not in the accessibility tree.
- **The same key again** before it has faded: the same item lights up from where it is, and the others go back.
- **Several at once, or one more while the band is closing:** the others go on from where they are drawn.
- **A band's last icon:** the band goes in under the core pill's end.
- **Another edge, size or face meanwhile:** the rest of it happens at once.
- A fan that opens meanwhile ends the sliding first, so it opens from where its icon belongs.
- `BandIconModel` keeps the row of a gone icon, marked `leaving`, until `drop()`, and only while there is motion and the bands are shown.

## Checked

- `bandiconmodel`: leaving rows, coming back, dropping. Renderer: `iconLeaves` looks at every step for six layouts (centered, one that crosses, both corners, a side edge); `iconsLeaveTogether`, `leavingIconTakesNoClicks`, `iconComesBackWhileItLeaves`, `clockRingAndHintFade`.
- On the Dell (Intel GPU, 3440x1440 at 1.25 and 120 Hz, the shell's `tools/smoothness`, five runs each): an icon that leaves, with and without one that crosses, and the ring and hint in and out. The longest gap between two frames is 10 to 11 ms in the median; most runs drop no frame, none more than one. The GUI thread works 0.4 ms a frame, at most 1.6 ms. Once it is over no more is drawn than on main.

## Open points, for the motion studies

- **An icon that crosses the clock.** Centered, the icons are shared evenly (rule 4.8), so about every second icon that leaves sends another to the other band. The study does not show it. It takes its new place at once, as before, when the others are half-way. It could also slide through under the clock.
- **An icon that arrives:** it fades in, but the others still make room in one step. The study shows only leaving.
- **The hint when the clock is pressed:** it fades over the pie that opens.

- **Seen while measuring, not from here:** with no sound server in the session the host asks for one every 2 s, and that holds the GUI thread for about 25 ms, also on main (`retryMs` in `microphonestatus.cpp` and `audiodevices.cpp`, or tick-tock-controls' `outputvolume.cpp`; not narrowed down). With PipeWire running it does not happen.

## Interface needs

- None.
