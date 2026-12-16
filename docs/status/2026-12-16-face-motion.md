# The animations follow the face (2026-12-16, branch `feat/face-motion`)

## Done

The maintainer, 2026-12-16: "All animations need to adapt to the selected clock face", and the hold highlight was wrong on the wide digital face.

- **One outline.** The clock as drawn now (`drawnClockRect`: its place and size, its ends always half its thickness) is what the plate, the shadow, the hover rim, the hold line and the contents use. How far it is folded (`bead`) and which face it shows (`faces`) are part of the same transition (`pose`) as that outline, so they agree in every frame, also when one change interrupts another.
- **The hold line** (`ClockOutline.qml`) runs round the clock's own outline, from the middle of its top, by length: one speed along the straight sides and round the ends.
- **Another face, placed or folded,** is a change of shape over 400 ms (PLACEHOLDER, as the hand's swing), not a jump. The old face's contents go in the first half and the new one's come in the second. Between two analog faces the hands stay.
- **The fold into the bead and back** moves the parts that stay (the time grows into its place in the bead, the bar goes with it) and fades the ones that go (day, date, numerals, minute ticks).
- **The press on the digital faces** (rule 4.3, plate p. 92: "an amber arc that folds into the aim pointer on press"). The pointer is the plate's small triangle on the rim, not a hand over the digits, and the time stays readable.
  - Digital: the arc draws in to its own end and the pointer grows there, then swings to the aim.
  - Wide digital: the plate draws no pointer for it. Proposed, for the maintainer to see in the filmstrips: the bar draws in to its own end, which lifts off as the same triangle and stands on the capsule's outline, where the line from the centre to the aim crosses it.
  - On release both go back the same way.
- Tests: renderer `shapesMoveTogether` looks at every frame (3,000 and more) of the fold, the pie opened from the bead, opening the bead, its refold, settling on another edge, back home, press and release, for the five faces on the bottom and the right edge, and of every face becoming every other, placed and folded. The plate is the outline, no text or bar or pointer leaves it, no two texts lie over each other, and the outline goes from one shape to the other without a jump. `holdRingFollowsTheOutline`; `turnsACorner` covers the turn. With the look switched at once instead, the test fails.

## Every animation against the five faces

R: already right. F: fixed (here, or in the two pull requests before it: #163, the parts' lengths; #165, the shapes). n/a: the face has nothing of the kind. Both edges are the bottom and a side edge; where they differ it says so.

| Animation | Minimal | Classic | Detailed | Digital | Wide digital |
|---|---|---|---|---|---|
| Hold line, 600 ms | R | R | R | R | F: round the capsule, lying and standing |
| Hover rim | R | R | R | R; F on the bead (a light rim, so the arc reads) | R on the bottom; F on a side edge |
| Carried: follows the pointer, the ten outlines, glide | R | R | R | R | R on the bottom; F from and to a side edge (#163) |
| Dodge and return along an edge | R | R | R | R | R on the bottom; F on a side edge |
| Turn between edges | R | R | R | R | F: turns with the pills, whole on screen, its text out of sight while askew |
| Fold into the bead, 320 ms | R | F: was the minimal bead at once | F | F | F: capsule to capsule |
| Open the bead, 600 ms; refold, 760 ms | R | F | F | F | F |
| Bead back home, 1280 ms | R | F | F | F | F |
| Bead dragged, settling, 320 ms | R | R | R | R | F: lying to standing |
| Bead flicked, its own time | R | R | R | R | R: its limit across the edge is the thickness, along it the core's, the clock's length |
| Sliver in and out, 400 ms; the amber at the clock | R | R | R | R | F: as long as the clock |
| Behind a fullscreen app, fade | R | R | R | R | R |
| Press and release: the amber into the aim | R: the hand swings | R | R | F: arc and pointer | F: bar and pointer |
| Aim: origin and reach | R | R | R | F: on the rim | F: on the capsule's outline; "on the clock" is the capsule |
| Another face, placed and folded, 400 ms | F | F | F | F | F: the shape too |
| Zoom, an icon more or less | R: at once (rule 1.15, LW-35) | R | R | R | F (#163) |
| Minute and second hands, arc, bar with the time | R | R | R | R | R |
| The home fan's dead zone | R | R | R | R | F for a click on the clock's ends (#165); the engine's zone itself stays round, half the clock's thickness |

Sizes across the edge still use the clock's thickness (`clockSize`): the footprint's thickness, the pills and the fan's dead zone. That is the same for every face.

## Open points

- For the motion studies: how one face becomes another, and the wide face's bar into the pointer.

## Interface needs

- None.
