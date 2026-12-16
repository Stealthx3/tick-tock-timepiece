# An icon that stays is never drawn as a new one (2026-12-16, branch `fix/icons-across-the-clock`)

## Done

- From the animations thread's recorded frames: a tray icon left the band, and Bluetooth, which had never left, faded in at its new place.
- Cause: centered, the icons are split evenly between the two bands (rule 4.8). When one goes, another may have to cross the clock. Each band kept its own icons, so the one that crossed was destroyed in the one band and arrived as new in the other. The same happened to every icon of the first band on a dodge to a corner, where there is one band, and on the way back.
- The icons are now one set for both bands, kept by key. Each is drawn inside the band it belongs to (its place, the band's hover, the group a screen reader names) and only changes bands. A new icon still fades in.
- Test: renderer `iconsCrossTheClock`: with a tray icon leaving and coming back, to a corner, to a side edge and back to the middle, the other icons keep their items, stay fully shown in every frame, and end where the layout has them. On main's code it fails in all five.

## Open points

- How an icon that leaves should animate: a study for the maintainer (integration, 2026-12-16). It still goes at once, and the band is shorter in the next frame. A crossing icon also takes its new place at once, with the band (LW-35).

## Interface needs

- None.
