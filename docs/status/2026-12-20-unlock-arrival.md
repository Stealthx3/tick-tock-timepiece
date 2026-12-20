# Arriving after unlocking (2026-12-20, branch `feat/unlock-arrival`)

The maintainer: when the screen is unlocked, the person's picture goes to where the clock is and turns into it, the recall and overview buttons come back, and the two halves of the band slide in and attach. This is The Timepiece's half; the lock screen is `tick-tock-shell`'s (`docs/lock-screen.md`, "The handover").

## Done

- **D-Bus:** `UnlockFrom(s)` on `/Timepiece`, the lock screen's JSON (`unlockarrival.h`). Read strictly: at most 8 KiB, version 1, every number finite and on the screen it names, the picture an absolute path. Anything else: no arrival, and The Timepiece is there as before.
- **The picture:** an ordinary PNG, JPEG, WebP, GIF or BMP file, at most 32 MB and 16384 px a side, read off the GUI thread and let go of once it has arrived. Else a head and shoulders.
- **The lock** is followed through `org.freedesktop.ScreenSaver` (`ActiveChanged`, from the owner of that name only). A call is good for 3 s and for one unlock.
- **The way** (`arrivalT` 0 to 1 in 900 ms, times the effects speed): the picture travels and its ring of ticks closes under it; the recall and overview buttons grow out of it; it turns into the clock's face, the wide one's capsule too; the halves come in and give way to the bands. With one band (an aligned placement) each half becomes half of it. Folded, both go into the bead.
- **Only the drawing moves.** The pose, the input region and the published rectangles are The Timepiece's as it belongs from the first frame. A press, a pie, another placement or presence, or a new lock ends it at once. The host ends it before Qt Quick looks for what is under a press, so that press counts.
- **No arrival** behind a fullscreen app and as the sliver. Ember Still, or no animations: a fade of 320 ms.
- **Another screen:** where the login was on another output, a second surface there draws the picture and halves as far as they are on it. It takes no input and is mapped only for the arrival.

## What KWin shows in between

Filmed (every frame of KWin's screencast) with the real `kscreenlocker_greet` and authenticator in a nested KWin 6.8.4, in a container, with a stand-in lock screen. Times from the `UnlockFrom` call:

| | |
|---|---|
| the greeter's window is gone, KWin draws black | 8 to 19 ms |
| `ActiveChanged(false)` | 30 to 39 ms |
| first frame of the desktop | 44 to 55 ms |

- **One or two black frames** at 60 Hz (more on a busy machine: up to 125 ms seen). KWin draws nothing but the lock screen while locked, and its window closes before the greeter has ended. There is no fade of KWin's. Nothing in The Timepiece can draw over that without Plasma's lock screen overlay protocol (open points).
- **While locked, this surface gets no frame callbacks.** Qt can draw one more frame, then none: without care the first desktop frame is The Timepiece as it was, and the arrival starts after it. So the host unmaps the surface as the call comes and maps it again, and the one frame a new surface always draws is the arrival's first.
- **Measured:** at 1280x800 the first desktop frame has the picture, within a pixel of the greeter's, in 6 of 6 runs. At 1600x900 and 1600x1000 it was one frame late (about 55 to 70 ms), drawn on the processor.

## Tests

- `renderer_test`: `arrivesFromTheLockScreen` (nine placements, the wide face, the bead: starts where the call says, always nearer, input region still, last picture the same as at rest), `arrivalEndsAtOnce`, `arrivalWithoutMotion`.
- `host.unlock-arrival`: what is read and refused, which files are pictures, an old call, a call used once, a new lock.
- e2e `arrival` and `arrival-two` (two outputs), with a stand-in `org.freedesktop.ScreenSaver` (`timepiece-test-window --screensaver`).
- Passed on Arch (Qt 6.12, KWin 6.8.4) and Ubuntu (Qt 6.10, KWin 6.6.7); on Debian 13 (Qt 6.8) the build and the host test.

## Open points

- **Not tried on a GPU:** the Dell was unreachable. To look at there: whether the first desktop frame has the picture at its size, and how smooth it is.
- **The black frames.** With `kde_lockscreen_overlay_v1` a surface stays visible over the lock screen and through the black (tried with a plain disc). It would mean The Timepiece draws over the lock screen: the maintainer's decision, so not built.
- **What is on the halves:** the call says where they are, not what they show. They set out with the network, volume and battery glyphs The Timepiece knows; a keyboard layout is not among them.
- PLACEHOLDERS: the 900 ms and each part's share of it, the 320 ms fade, the figure.

## Interface needs

`tick-tock-shell`: the lock screen's call. `picture.d` is the diameter with its ring; `file` is a path, not a URL.

**Without a picture** it draws the login screen's person (tick-tock-themes, `startup/login/icons/person.svg`), as the lock screen does, not the plate's head and shoulders: so nothing changes shape at the handover.
