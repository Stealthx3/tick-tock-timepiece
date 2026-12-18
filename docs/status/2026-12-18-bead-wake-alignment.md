# 2026-12-18: a woken bead opens with the look of where it sits

The maintainer, 2026-12-18: "When the timepiece comes out of bead mode, it expands to the configuration it is currently set to default as (in this case, centered) and not based on where its expanding from at that time. The expansion should expand based on where the bead is currently located, regardless of where it lives by default. For example, if the timepiece is in bead mode and moved to the bottom right corner of the screen, when woken up it should expand using the right-aligned timepiece look, not the centered one."

## Before
A click on the bead (rule 4.18) always opened the centered layout where the bead sat, on a side edge too, and in a corner the centered layout moved in from the edge, so the clock left the bead's spot.

## Done
- `OutOfWay` (core): the opened bead takes the layout of the zone the bead is in. The zones are the placements' own: the placement on the bead's edge whose clock spot is nearest, as `moveBead` already picks it (and, for a bead nobody moved, the placement it folded at). So: aligned to the right end near the right end of a top or bottom edge, to the left near the left, centered near the middle; on a side edge aligned to its top or bottom end (no side placement is centered). The default placement plays no part.
- It opens from the bead's spot: the clock stays where the bead was, and the rest of The Timepiece runs from it along the edge, moved in only as far as it must to stay on screen.
- `TimepieceController::fanAt`: an opened bead's fans face as at that placement (a quarter fan from the clock in a corner layout), no longer always the half fan of its edge.
- Afterwards nothing new: as rule 4.18 and the motion study "Opening the bead" say, it stays where it woke; left alone with no placement free it folds back into the bead on the same spot after 6 s, and when its default placement frees it goes home with the existing return. No new "go home" motion.

## Tests
- `renderer`: `wokenBeadTakesTheLookOfWhereItSits`, the bead dragged by hand to the bottom-right corner (right-aligned), the bottom edge right of the middle (right-aligned, the clock where the bead was), the bottom-left corner (left-aligned), the middle (centered), the top edge on the right, the right edge low (aligned to its bottom end) and the left edge high (aligned to its top end); then it folds back on the same spot. Six of the seven rows fail on main; the middle row guards the centered case.
- `core.outofway`: `openedBeadTakesItsZonesLayout` (the same zones), `openedBeadInACornerIsAlignedToIt` (was `openedBeadInACornerMovesInFromTheEdge`), and the expectations of `eachPlacementItsOwnLength` and `openedBeadFoldsBackWhenLeftAlone` that encoded the always-centered opening.
- With `TICKTOCK_TIMEPIECE_SNAPSHOT=<prefix>`, the bottom-right row saves the bead, the opening halfway (at twice the standard duration) and the opened Timepiece.

## Open points
- The design documents still say "default layout" (artbook rule 4.18, `shell-settings.md`) and "the default (centered) layout" (motion study "Opening the bead", `motion-guesses.md`, `motion-brief.md`). This change follows the maintainer's request of 2026-12-18; the integration session should route the wording to those documents.
- Rule 4.10 (phones and tablets: "the first tap wakes the bead and expands The Timepiece where it sits") reads the same way; nothing here changes phones or tablets.
- A bead near the middle of a side edge opens aligned to the nearer end, since no side placement is centered. Whether the middle of a side edge should open centered along it, as before, is for the maintainer.
- A bead left on the bottom edge right of the middle but not in the corner now opens right-aligned with a quarter fan from its clock, as in the corner layout; rule 4.2 speaks of the quarter fan "in a corner".

## Interface needs
None: `centeredLayout`, `orderDirection`, `placement` and `footprint` keep their meaning; only their values for an opened bead change.
