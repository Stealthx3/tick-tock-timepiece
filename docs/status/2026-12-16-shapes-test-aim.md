# shapesMoveTogether moves to a new pixel for each press (2026-12-16, branch `fix/shapes-test-aim`)

## Done

- The test failed every time in the shell's job without Plasma (Arch, Qt 6.12.1): after a press the clock had no aim. Not the renderer's speed: 400 ms later it was the same, and the next pointer move put it right.
- **Why:** the test moved the pointer to the very same pixel after every press. tick-tock-input's `PieInputArea` remembers where it last saw the pointer, also from when the pie was last open, and takes a pointer back at that pixel for one that has not moved. It passed only where a frame between the click and the move showed the area the pointer over the clock first.
- Each press now moves to another pixel. Tests only; the clock is unchanged.

## Open points

- For a person: a pie opened with a click, and the pointer then landing in one step on the pixel where it last was in a pie, has no aim until the pointer moves again. For tick-tock-input: forget the last position when the pie closes, but keep "a still pointer is not input" for a pie opened by a key (`modifierTapped` sets it).

## Interface needs

- None.
