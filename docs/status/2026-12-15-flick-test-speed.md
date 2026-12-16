# The announce test's flick no longer depends on the machine's speed (2026-12-15, branch `fix/flick-test-speed`)

## Done

- e2e `announce` failed on the Ubuntu 26.04 leg of pins round 30 (shell#113): the bead was let go without counting as a flick. The release velocity is measured from when the app handles each move, over the last 80 ms. A busy machine spaces the moves out, and the speed falls under the threshold (600 px/s).
- New test hook on `org.ticktock.Timepiece`: `SetReleaseVelocity(x, y)`, in px/s, for the bead's next release only. `announce` sets 1400 px/s before its flick. The press, the drag and the release are still real input.
- The threshold, the friction and the measuring are unchanged. The checks are stricter: the bead rests exactly 392 px past the drop, and the signal has `MoveMs` 560 and OutQuad.
- Dell: the whole suite passes, 51 of 51 (33 end to end).
- Reproduced on the Dell with the whole test on one core shared with six busy loops: the old test failed 2 of 4 runs, with the same output as the CI; the new one passed 4 of 4.

## Open points

- The measured velocity is covered by the renderer test `flickTheBead` only. It moves at 4000 px/s, so it has more room than `announce` had, but it is still timed.

## Interface needs

- None. `SetReleaseVelocity` is there for other projects' end-to-end tests that flick the bead (tick-tock-notifications' `followbead` uses the same timed moves).
