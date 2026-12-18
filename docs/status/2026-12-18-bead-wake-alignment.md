# 2026-12-18: a woken bead opens with the look of where it sits

The maintainer, 2026-12-18: "When the timepiece comes out of bead mode, it expands to the configuration it is currently set to default as (in this case, centered) and not based on where its expanding from at that time. The expansion should expand based on where the bead is currently located, regardless of where it lives by default. For example, if the timepiece is in bead mode and moved to the bottom right corner of the screen, when woken up it should expand using the right-aligned timepiece look, not the centered one."

## Before
A click on the bead (rule 4.18) always opened the centered layout where the bead sat, on a side edge too, and in a corner the centered layout moved in from the edge, so the clock left the bead's spot.

## Done
- `OutOfWay` (core): the opened bead takes the layout of the zone the bead is in. The zones are the placements' own: the placement on the bead's edge whose clock spot is nearest, as `moveBead` already picks it (and, for a bead nobody moved, the placement it folded at). So: aligned to the right end near the right end of a top or bottom edge, to the left near the left, centered near the middle; on a side edge aligned to its top or bottom end (no side placement is centered). The default placement plays no part.
- It opens from the bead's spot: the clock stays where the bead was, and the rest of The Timepiece runs from it along the edge, moved in only as far as it must to stay on screen.
- Quarter fans only in a real corner (the maintainer, 2026-12-18, after the pictures): `OutOfWayState::corner` is true at a placement aligned to a corner, and for an opened bead only when it sits at that placement's own spot. `TimepieceController::fanAt` opens an opened bead's fans as at its placement there, and as the half fan of its edge everywhere else (a bead woken right or left of the middle has the aligned look and the half fan).
- Afterwards nothing new: as rule 4.18 and the motion study "Opening the bead" say, it stays where it woke; left alone with no placement free it folds back into the bead on the same spot after 6 s, and when its default placement frees it goes home with the existing return. No new "go home" motion.

## Tests
- `renderer`: `wokenBeadTakesTheLookOfWhereItSits`, the bead dragged by hand to the bottom-right corner (right-aligned), the bottom edge right of the middle (right-aligned, the clock where the bead was), the bottom-left corner (left-aligned), the middle (centered), the top edge on the right, the right edge low (aligned to its bottom end), the right edge's bottom corner, and the left edge high (aligned to its top end). The fan from its clock is a quarter only in the three corner rows, the half fan of its edge elsewhere. Then it folds back on the same spot. Seven of the eight rows fail on main; the middle row guards the centered case.
- `core.outofway`: `openedBeadTakesItsZonesLayout` (the same zones, and which of them are real corners), `openedBeadInACornerIsAlignedToIt` (was `openedBeadInACornerMovesInFromTheEdge`), and the expectations of `eachPlacementItsOwnLength` and `openedBeadFoldsBackWhenLeftAlone` that encoded the always-centered opening.
- With `TICKTOCK_TIMEPIECE_SNAPSHOT=<prefix>`, the bottom-right row saves the bead, the opening halfway (at twice the standard duration) and the opened Timepiece.

## Decided (the maintainer, 2026-12-18, after the pictures)
- The middle of a side edge: the nearer end's aligned look is fine, as built.
- The quarter fan only in a real corner (above).
- The design documents' wording (rule 4.18 in `artbook-rules.md`, `shell-settings.md`, the motion study notes in `motion-guesses.md` and `motion-brief.md`) lives in `tick-tock-shell` and is updated by its own docs pull request.

## Open points
- Rule 4.10 (phones and tablets: "the first tap wakes the bead and expands The Timepiece where it sits"): nothing here changes phones or tablets.

## Interface needs
None: `centeredLayout`, `orderDirection`, `placement` and `footprint` keep their meaning; only their values for an opened bead change.
