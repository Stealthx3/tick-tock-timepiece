# The motion test records a move to its end (2026-12-19, branch `fix/motion-refold-window`)

e2e `motion-scaled` failed now and then on slow CI machines: it records a transition for a fixed time, and the fold into the bead was still running when that ended (unfold 0.178 at the last frame). The clock moved as it should.

- `sample` in `tests/e2e/session.sh` now keeps recording while the Timepiece says `Morphing`, 6 s more at most, and takes one last frame after it.
- **Checked:** with the recording cut to 1.2 s and to 1.5 s, so it ends mid-fold, `motion` and `motion-scaled` fail before this change and pass after it.

Open points: none. Interface needs: none.
