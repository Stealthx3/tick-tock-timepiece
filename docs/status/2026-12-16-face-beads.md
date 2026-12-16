# The wide face stands on side edges, and every face has its own bead (2026-12-16, branch `feat/face-beads`)

## Done

Two requests of the maintainer, 2026-12-16, seen with the wide digital face at right-top, zoom 1.24, scale 1.25.

- **The wide digital face was cut off on a side edge.** The clock was a disc there while the face still drew its wide row. It is now a capsule of the same size on every edge (104 by 44 at the clock's size 44), standing on the side edges with upright text stacked: hours over minutes, the minutes bar, the day in amber, the date. Around a corner the capsule turns with the pills. Its text is out of sight while it stands askew, and it stays whole on screen.
- **The bead follows the face** (it was always the minimal one), at 75 % (rule 4.22), and a face chosen while folded changes it at once (how it gets there is the next pull request, the animations):
  - minimal and classic: as placed;
  - detailed: hour ticks, long and light at the quarters, and the second hand; without the minute ticks, the numerals and the date, which run together at that size;
  - digital: the time in the amber minutes arc, without the date;
  - wide digital: a capsule along its edge with the time and the minutes bar, stacked on a side edge. It is 75 % across, and only as long as its time needs (about 59 by 33). The length is measured from the widest time of the day, so it does not change with the minutes.
- **The maintainer's decisions, 2026-12-16,** from the pictures: "the bead is round" (rule 4.18) does not hold for wide digital; its bead's length is an exception to rule 4.22's 75 % (its thickness is not); the digital bead keeps its time on one line.
- **What assumed a round clock or bead** now takes the capsule: the bead's rectangle, footprint and input region, the shadow, the hold ring, the sliver's amber mark and the aim ("the pointer is on the clock"). The open bead needed no change. A dragged or flicked bead stops as far from a corner as it lies from its own edge.
- **Found on the way:**
  - a click near an end of the wide clock did not leave the home pie open, on the bottom edge too: the engine's dead zone is round;
  - at the smallest zoom the digital face's arc ran into its digits;
  - the day's name was always English; it now follows the language, in a smaller size when it is long;
  - the digital faces' aim pointer was missing with the Timepiece pie open (only the home pie showed it).
- The hovered digital bead lights its rim in the text's colour, not amber, so its arc still reads.
- Tests:
  - renderer `textInsideThePlate`: the ink of every text inside the plate with a margin, for the five faces, on the bottom and both side edges, placed and as the bead, at zoom 1, 1.24, the smallest and the largest, with the widest short day name of every language Qt knows; also at ratio 1.25 (`renderer.text-inside-125`). With main's face it fails for the wide face on the side edges, by 17 px at zoom 1.24;
  - renderer `beadFollowsTheFace`, `wideClockEndsAreTheClock`, `turnsACorner` (the capsule on screen throughout); core `wideBeadLiesAlongItsEdge`;
  - e2e `facebeads` and `facebeads-125`: real drags to all four edges, another face while folded, a click at the bead's end.

## Open points

- For the artbook: rules 4.18 and 4.22 and a plate for the standing wide face and the five beads. The standing layout's spacing is a PLACEHOLDER.

## Interface needs

- **For tick-tock-notifications** (done there in notifications#77)**:** their sizes came from the height of `ClockRect` (`NotificationCenter::applyMetrics`, `m_anchor.clock.h`). Standing on a side edge, the wide clock is 104 high and 44 thick, so their pills there are drawn at 565 by 102 instead of 260 by 54. They need the clock's thickness, `min(width, height)`. Measured in their `edges` case with `Face=wide-digital`: with that one change all ten placements are right again. Their `follow`, `followbead`, `edges`, `bead` and `recallzoom` pass against this branch, with the usual face and with the wide one, before and after the change; none of them checks the size.
- `ClockRect` and `Footprint` of the bead are no longer always square: with the wide face about 59 by 33, or 33 by 59 on a side edge.
