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

- **One or two black frames** at 60 Hz (more on a busy machine: up to 125 ms seen). KWin draws nothing but the lock screen while locked, and its window closes before the greeter has ended. There is no fade of KWin's. The picture blinked once; now it is drawn over them (below).
- **While locked, this surface gets no frame callbacks.** Qt can draw one more frame, then none: without care the first desktop frame is The Timepiece as it was, and the arrival starts after it. So the host unmaps the surface as the call comes and maps it again, and the one frame a new surface always draws is the arrival's first.
- **Measured:** at 1280x800 the first desktop frame has the picture, within a pixel of the greeter's, in 6 of 6 runs. At 1600x900 and 1600x1000 it was one frame late (about 55 to 70 ms), drawn on the processor.

## Over the lock screen (the maintainer, 2026-12-20: "Remove the blink")

From the lock screen's call until the arrival's first frame is on the desktop, the picture and both halves are drawn where the call says, over the lock screen and through KWin's black, by The Timepiece (`lockoverlay.h`, `UnlockArrival::considerOverlay`, `TimepieceHost::onOverlay`).

- **Three surfaces on each screen**, made as the lock begins where the lock screen's picture and halves can be (`UnlockCall::areas`), empty, and allowed over the lock screen then (`kde_lockscreen_overlay_v1`). An empty surface is not shown and takes nothing. A new surface would be too late: it waits for KWin's answer before its first frame (10 ms and more while KWin is busy), and the greeter's window goes 5 to 20 ms after its call (one film in twelve had a black frame without the picture that way).
- **Drawn at once**, 1 to 3 ms after the call, on the processor, as the arrival draws its start (`ArrivalPicture.qml`, `ArrivalHalf.qml`): the person's picture, read as the lock began, its amber ring and ring of ticks, the halves with their ticks, glyphs and charge. Before The Timepiece does anything else for the call.
- **Handed over without a step:** the arrival waits at its start until its second frame has been drawn (Qt draws that only once KWin has shown the first), then the overlay goes and the arrival moves. Filmed: the last overlay frame and the arrival's first are within one device pixel (shift 0,0; a mean difference of 1 to 2 of 255).
- **Gone** then, or after 400 ms at the latest, when the screen is locked again, when the arrival ends (a press), or with another call from the lock screen; all its surfaces go with the overlay, or with the lock.
- **Never input:** no keyboard interactivity, an input region of one pixel off each surface, transparent for input. KWin gives the keyboard to nothing but the greeter while locked anyway.
- **None** with Ember Still or without animations (the fade, as before), behind a fullscreen app, or where there is no clock to arrive at.

### What KWin allows (its source, 6.8 and master)

- **Who:** from KWin 6.8 every client that is not sandboxed (Flatpak or Snap, found by cgroup or the security-context protocol); in 6.6 and 6.7 only programs whose desktop file names it in `X-KDE-Wayland-Interfaces` (ours does now). So any program of the session outside a sandbox can already draw over the lock screen itself.
- **What:** `allow(surface)` before the surface is mapped (a mapped one ends the client's connection) marks that window for as long as it lives. While locked it is drawn, in KWin's overlay layer above the greeter, at any size and place, and gets pointer and touch wherever its input region is; the keyboard never.

### Which calls (UnlockArrival::considerOverlay), in this order

1. The screen is locked (`org.freedesktop.ScreenSaver`, from the owner of that name).
2. Not Ember Still.
3. One for each lock.
4. On a screen of ours, and as Ember's lock screen has it there (`UnlockCall::asOnTheLockScreen`, with `Geometry.js`'s lengths): the picture no larger than the login's, in the middle, and no lower than the lock screen ever puts it, so above the field and the messages under it; each half the band's height, in its bottom corner, away from the middle.
5. The person's own picture (AccountsService's or `~/.face.icon`, read as the lock began), or none.
6. **From the greeter:** the call's D-Bus sender is a connection of a process whose parent is the owner of `org.kde.KWin` and which runs `kscreenlocker_greet` (its program file, or its name where the greeter keeps that file closed). Found as the lock begins and as connections come, not at the call: the greeter is gone a few ms after it.

While it is drawn, other programs' calls are not even taken.

### What a hostile program can still do

- **Through The Timepiece, nothing over the lock screen** unless it is KWin's child running `kscreenlocker_greet`. A program that could be that (made KWin's input method under that name) could show, for at most 400 ms once a lock, the person's own picture and The Timepiece's halves at the lock screen's own places: nothing of its choice, no text, no input, not over the field. It could do more without The Timepiece: an input method is drawn over the lock screen anyway.
- **Without The Timepiece**, as before: an unsandboxed program can take the protocol itself and draw anything over the lock screen, or put its own lock screen into `~/.local/share` for the greeter to load. A sandboxed one can do neither, and its calls are refused (rule 6).
- **Calls of others** before the lock screen's can still change where the arrival sets out on the desktop after the unlock (as before), and a broken call from the lock screen itself only means no overlay: the blink, nothing worse.

### Filmed

The real `kscreenlocker_greet` and authenticator (PAM, a password typed through KWin's fake input), Ember's lock screen from tick-tock-shell's `feat/ember-lockscreen`, in a headless nested KWin 6.8.4 on Arch (Qt 6.12), composited on the processor, every frame of KWin's screencast; the made-up person Alex. Times after the call:

| | overlay drawn | greeter's last frame | first black frame | first desktop frame | handed over | frames without the picture |
|---|---|---|---|---|---|---|
| 1920x1080, scale 1 (8 runs) | 1 to 3 ms | up to 26 ms | 15 to 39 ms | 52 to 88 ms | 94 to 126 ms | none |
| 3440x1440, scale 1.25 (3 runs) | 2 ms | 43 to 48 ms | 62 to 67 ms | 97 to 113 ms | 134 to 138 ms | none |

Films, the frames around the unlock and their tables: the maintainer's `Ember-assets/pr7-no-blink/` (with an early try whose overlay came too late, to show the blink).

## Tests

- `renderer_test`: `arrivesFromTheLockScreen` (nine placements, the wide face, the bead: starts where the call says, always nearer, input region still, last picture the same as at rest), `arrivalEndsAtOnce`, `arrivalWithoutMotion`.
- `host.unlock-arrival`: what is read and refused, which files are pictures, an old call, a call used once, a new lock. Over the lock screen: Ember's places at three sizes and what is not (too large, off the middle, over the field and the messages, halves out of their corners), that what can be drawn is on the surfaces made for it, which process is the greeter, which calls are drawn (unlocked, another program, not over D-Bus, Ember Still, another picture or screen: none), the 400 ms limit, one for each lock, many in a row, a new lock.
- e2e `lockoverlay`: through the production binary, with a stand-in greeter by its name that KWin starts (`tests/e2e/greeter.cpp`): no overlay unlocked, from another program, too large, over the field, with Ember Still, or for 20 calls in a row; the greeter's call is drawn, a press and a key where the picture is go to the window under it, it is gone after 400 ms, one for each lock, and it is handed over to the arrival.
- e2e `arrival` and `arrival-two` (two outputs), with a stand-in `org.freedesktop.ScreenSaver` (`timepiece-test-window --screensaver`).
- Passed on Arch (Qt 6.12, KWin 6.8.4) and Ubuntu (Qt 6.10, KWin 6.6.7); on Debian 13 (Qt 6.8) the build and the host test.

## Open points

- **Not tried on a GPU:** the Dell was unreachable. To look at there: whether the first desktop frame has the picture at its size, and how smooth it is.
- **The black frames:** built (above). Not tried on a GPU either.
- **The ring at the handover:** the lock screen's ring of ticks round the picture is grey, the arrival's all lit (amber); with the overlay it lights at the call, over the greeter's last frame, not at the desktop's first.
- **What is on the halves:** the call says where they are, not what they show. They set out with the network, volume and battery glyphs The Timepiece knows; a keyboard layout is not among them.
- PLACEHOLDERS: the 900 ms and each part's share of it, the 320 ms fade, the figure.

## Interface needs

`tick-tock-shell`, optional: the greeter could wait for an answer before `Qt.quit()` (at most some 100 ms), which The Timepiece would give once its overlay is drawn. Not needed in the films (drawn 1 to 3 ms after the call, the greeter's window gone 5 to 20 ms after it), but it would close that race on a machine slower still.


`tick-tock-shell`: the lock screen's call. `picture.d` is the diameter with its ring; `file` is a path, not a URL.

**Without a picture** it draws the login screen's person (tick-tock-themes, `startup/login/icons/person.svg`), as the lock screen does, not the plate's head and shoulders: so nothing changes shape at the handover.
