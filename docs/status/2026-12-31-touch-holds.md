# Holds and the clock's pinch for fingers (2026-12-31, branch `feat/touch-holds`)

The approved touch gestures of release 2 on The Timepiece: the gesture vocabulary (30 December 2026), artbook rules 1.15, 2.17 and 2.18, and the device matrix's touch row. Each fault was first seen in a failing test.

## Done

| A finger | Before | Now |
|---|---|---|
| Holds Wi-Fi, Bluetooth, Night light (or Brightness, with a Display list) in the status pie | Nothing; the pie closed on the lift. The code wanted the slice aimed before the press, and the input layer's own hold then went back | Its list or pad opens after 500 ms |
| Pinches the clock | Home opened, no zoom | Zooms The Timepiece in the matrix's 12% notches. Home closes again as the second finger lands, nothing is chosen and nothing moves |
| Holds a tray app, in the band or in the Tray apps ring | The app was activated; in the ring, back | The app's menu. Never also activated |
| Holds a status icon | The Timepiece was picked up at 600 ms | The status pie, as a right-click there |
| Holds the status band | The same | The status pie its press opened stays |
| Holds the recall button | The recall list, on the lift | The notifications' history, and not the list too |
| Holds, slides to a slice and lifts | – | Chooses it (rule 2.17). Lifted where it is, the pie stays open |

- **`FingerPress`** (`src/renderer/fingerpress.*`, C++, because QML shows neither a touch's times nor whether a MouseArea's press is a finger's): watches the window's touch events before Qt Quick gives them on, and changes nothing until a hold or a second finger. Then it takes the finger, which cancels the press of whatever was under it, and reports the rest of its way. The rules are in `Timepiece.qml`, under "Fingers".
- **The vocabulary's rules:** a hold is judged by the events' own times, also when the lift, or the slide after it, is handled before the timer (rule 5). That holds for the clock's move too: on a busy computer a hold and slide there was taken for a stroke into home, and chose a slice of it. A second finger, or a touch the compositor takes, ends the press with nothing chosen: a pie it opened closes, a carried Timepiece or bead goes back (rule 4). In the pie that a hold opened, the pie stays.
- **A pinch counts its own notches** and gives the input layer whole ones: that one drops the part of a notch it has after 300 ms without a change, and two fingers that rest are still in their pinch.
- **Shared values** from tick-tock-input's `GestureValues` in place of the local ones: the move hold (600 ms), the list hold (500 ms), the press and hold (500 ms, 12 px) and the flick (600 px/s).
- **A finger activates a tray app as it lifts**, not on the press: until then it may be a hold.
- **With a pie open**, a finger pressed on the clock, the status band or an icon goes over to that pie, and now also chooses there in the same stroke.

## For the mouse, the touchpad and the pen

Only the shared values change something:

- Holding Wi-Fi, Bluetooth, Night light or Brightness opens the list after 500 ms, before 600 ms.
- A press becomes a stroke, or a drag with the move modifier, past 12 px. Before it was Qt's drag distance, 10 px unless Plasma's setting says otherwise. The same for the pen's swipe at the sliver.

## Choices made here

- **A finger moves The Timepiece from the clock only.** Held on a band, 500 ms now opens what a right-click opens, so the 600 ms move cannot follow it: one press, one result. The mouse and the pen still move it from a band.
- **Where a pinch counts as on the clock:** either finger on it, or the middle between them, since the clock (48 px) is smaller than two fingertips. Not once the first finger has moved 12 px or carries The Timepiece; then the second finger only cancels.
- **Night light's pad** opens on the hold, but the rest of that press does not turn it: it is a control, not a pie.
- **The bare ends of a band with only tray apps** do nothing on a hold, though a right-click there opens the Timepiece pie. That pie by touch waits for the maintainer, with the hold on the clock.

## Tests

- Renderer, with touch events: `gestureValuesAreTheSharedOnes`, `fingerHoldOpensTheLists`, `pinchZoomsTheClock`, `fingerHoldOnATrayApp`, `fingerHoldInTheTrayAppsRing`, `fingerHoldOnTheBandAndRecall`, `aSecondFingerOrALostTouchCancels`, `aSlideAfterALateHoldIsNoStroke` (all eight fail without the change), and `aPinchOverAnOpenPieStaysThePies`, which guards what worked.
- New e2e case `touch`: the same on the nested KWin's touch screen, with a real tray app.

Against tick-tock-input at dd58eb9 and the other projects at their current main, in the integration build:

| | Before | After |
|---|---|---|
| This project's tests, Arch (Plasma 6.8) | 76 of 78 | 77 of 79 |
| The same, Ubuntu 26.04 (Plasma 6.6) | not run | 78 of 79 |
| The new tests 20 times, Arch | – | renderer 20, e2e 20 |
| 20 times under CPU load (four busy loops on the same two cores) | – | renderer 20, e2e 20 |

- `e2e.crash` failed in each of these full runs, before the change as well, and passes alone. After the change it is the check `no-process-left`; which one it was before was not kept.
- Before the change `host.desktop-file` also failed, for a library that build had left out. After it, `host.onscreen-keyboard` failed once on the busy machine (`tabletModeAndModes`), and passed 5 of 5 alone.

## Open points

- **Two fingers that land at the same moment:** KWin gives each finger to the window under it, and The Timepiece takes the whole screen only once the first finger has opened the pie. In the nested KWin a second finger beside The Timepiece was not seen at 1 ms after the first and was seen from 4 ms on. In a session it is about a frame. On The Timepiece itself both are always seen.
- **The history pie in one stroke:** tick-tock-notifications opens it in its own process, so the finger that held recall cannot go on into it. It stays open for the next tap.
- Not tried on a real touch screen.

## Interface needs

**tick-tock-input at dd58eb9 or later** (matrix format 16, tick-tock-input#66), for `GestureValues` in `org.ticktock.input`. tick-tock-shell still pins c17a4b1, which does not have it, so its pin has to move with or before this project's: without `GestureValues` The Timepiece has no hold times.
