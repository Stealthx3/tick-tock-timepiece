# The wide clock no longer covers its buttons (2026-12-16, branch `fix/stale-segments`)

## Done

- The maintainer, 2026-12-16, at scale 1.25 with the wide digital face: dragged from right-top to bottom-left, the clock lay over the notification and overview buttons. The footprint had the right length, but the segments still held the clock's length on a side edge.
- **Cause: a circle.** Timepiece.qml gave the controller the length of the layout it was in. That length depends on the controller's own answers: `vertical` (the wide clock is longer on the top and bottom edges) and `centeredLayout` (centered, the icons take two bands, with more padding). Each move changed the answers, then the length, then the answers again. QML stopped it half way ("Binding loop detected") and left `segments` behind. At the centered placements `centeredLayout` changes too and reads the segments again, so it did not show there.
- **No way back any more.** The controller has one property, `parts`, in place of `extentLength`, `extentThickness`, `clockLength` and `clockOffset`: the clock's length on the top and bottom edges and on a side edge, what comes before and after it centered, what follows it aligned, and the thickness. They are written together, and none of them reads an answer of the controller's.
- The core works out each placement's own length from them (`Parts` in `placement.h`). So a dodge judges a placement by the length it would have there, not by the one it has now. Before, the bottom corners were judged too short from a side edge.
- While one of its pies holds it still, a face or an icon that changes there gets its room at once, at the same placement. The footprint used to wait until the pie closed.
- Tests:
  - renderer `partsFollowEachOther`: all five faces, from every placement to every other; another face, a zoom, an icon more, the bead, the bead on a side edge and opened there, at every placement; a face chosen while its pie is open; and dragged between side edges and corners. After each, the parts follow each other without overlap, the clock's part is its rectangle, and the footprint is their sum, on screen;
  - core `eachPlacementItsOwnLength`;
  - e2e `parts`, and `parts-125` at scale 1.25: the wide face with several icons at zoom 1.24 and with real motion, between side edges and corners, over D-Bus and carried by hand;
  - "Binding loop detected" fails any renderer test and any e2e case. One known loop is let through by its file and property: tick-tock-themes' Repeater over the levels folding away (`ThemedLook.qml`, property `model`).
- On main's code the new tests fail: the two loops of the workstation's journal (`vertical`, `segments`) in every run, a stale footprint with a pie open, and in `parts-125` the fault itself. From right-top to bottom-right, the clock lay past the screen's edge in a footprint too short for it; in four other moves to a side edge, it stood apart from its buttons.

## Open points

- For tick-tock-themes: the binding loop in `ThemedLook.qml` named above. The exceptions in `tests/renderer_test.cpp` and `tests/e2e/run-e2e.sh` go once it is fixed.

## Interface needs

- None: `ClockRect`, `RecallRect`, `OverviewRect` and `Footprint` are as documented, and now agree.
