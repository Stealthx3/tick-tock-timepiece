# The detailed face draws once a second (2026-12-16, branch `fix/detailed-face-idle`)

## Done

Found by the animations thread: the detailed face drew about 50 frames a second all day with nothing happening; the classic face none.

- **Why:** the second hand needs the time every second. With it the minute hand's angle changed by 0.1 degrees, and each change started the hand's whole 400 ms swing, so the surface drew at the screen's rate for nearly half of every second.
- **Now** the hand steps when the step is too small to see (up to half a degree). It swings as before to the aim and back, and for a whole minute.
- **The seconds are followed only while the second hand can be seen** (`secondsSeen`): not behind a fullscreen app, not as the sliver, and not while the surface is unmapped or the compositor asks for no frames, as when the screen is off. Otherwise Plasma's clock is followed by the minute.

Frames drawn in 10 s at 60 Hz (the new D-Bus test property `FramesDrawn`):

| | Before | After |
|---|---|---|
| Classic | 0 | 0 |
| Detailed | 270 | 10 |
| Detailed, as the bead | 271 | 10 |
| Detailed, behind a fullscreen app | 0 | 0 |
| Detailed, no frames asked for (screen off) | 0 | 0 |
| Detailed, on again | 271 | 10 |

- Tests: renderer `secondsCostOneStep`; e2e `idle`, the table above. KWin's virtual screen cannot be turned off, so the case pauses its own nested KWin instead: the same for an app as a screen that is off, for which KWin stops its render loop.

## Open points

- A real screen turned off was not tried.

## Interface needs

- None.
