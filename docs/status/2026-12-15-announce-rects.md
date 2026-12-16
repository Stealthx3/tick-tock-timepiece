# The rectangles are announced, one signal per frame at most (2026-12-15, branch `feat/announce-rects`)

## Done

- For notifications#73, so its pills can drop the twice-a-second reading: `Footprint`, `ClockRect` and `RecallRect` on `org.ticktock.Timepiece` are announced with PropertiesChanged when they change, also on their own (icons coming and going, a zoom, the bead moved along its edge). `Presence`, `Placement`, `MoveMs` and `MoveEasing` were already (PR 158).
- **One signal per frame at most**, by the screen's refresh rate, with what changed since the last one. The first change goes out at the end of the same event loop pass, not a frame later.
- **Each signal carries its move:** `MoveMs` and `MoveEasing` are always in it, changed or not. Before, Presence and Placement went out at once, ahead of the move's new MoveMs, so a listener could read a new place with the previous move's time.
- **While the bead is carried** the rectangles do not change: they say where it belongs, and that changes once, when it is let go. The signal then has the settle's time (320 ms, InOutCubic), or for a flick its coasting time and OutQuad.
- **Fixed on the way** (a fault of PR 158): a flick that coasts exactly as long as a dodge's slide (600 ms) was taken for an ordinary move and given 320 ms, unlike the drag shift it adds up with.
- Tests:
  - the new e2e `announce` reads the signals as they go out. Each check is on one signal: an icon coming and going, a zoom, the bead, the bead dragged along its edge, and flicked. It also checks that a burst of 60 zooms is coalesced and its last signal is true, and that every signal has its move.
  - renderer `flickKeepsItsOwnTime`: flicks of 450, 600 and 900 ms keep their time.

## Open points

- None.

## Interface needs

- Met, for tick-tock-notifications: `Footprint`, `ClockRect` and `RecallRect` in PropertiesChanged, always with `MoveMs` and `MoveEasing`.
