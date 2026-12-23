# 2026-12-23 · Battery pie: keyboard light, Keep awake, other batteries (feat/battery-pie-more)

**Status:** ready for review. Missing tools lines 1, 11 and 12 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved them all, 2026-12-22). Batch 1 of the missing tools.

## What it does

- **Keyboard light (line 1):** a second dial in the Battery pie, on tick-tock-controls' new `KeyboardBrightness` binding (Stealthx3/tick-tock-controls#115). It shows only when the keyboard has a backlight; an older tick-tock-controls has no binding, and the dial is left out.
- **Keep awake (line 11):** a flip slice. On, this process holds sleep and screen locking, as Plasma's battery applet's "Manually block sleep and screen locking" does (`org.freedesktop.PowerManagement.Inhibit` and `org.freedesktop.ScreenSaver`). The holds go when it is turned off or the process ends. Its second line names the other apps blocking sleep (PowerDevil's PolicyAgent), this process's own hold left out.
- **The Battery glyph** shows while something keeps the machine awake (rule 4.12, "in use"), not only while the battery is low. On a machine with no battery, its hub reads "Kept awake".
- **Other batteries (line 12):** a slice opening the mouse's, headset's, phone's… charge (UPower devices that are not the power supply), each with its kind's icon.
- **The battery's health:** UPower's Capacity, on the Power settings… slice's second line ("Battery health 87%"), read in the hub when it is aimed.
- Everything is read again when the pie opens.
- Wording is PLACEHOLDER.

## Tests

- `host.status-bindings`: UPower's device kinds; Keep awake holds and lets go of both, including a turn-off before the answers come; the inhibitors from a stand-in PolicyAgent, each once, this process's own left out, followed on InhibitionsChanged.
- `renderer.timepiece`, `batteryPieMore`: the glyph while an app blocks sleep; the eight slices in order; the states; Other batteries opens the list.
- e2e `batterypie`: the Battery pie in a nested KWin on stand-ins for UPower and PowerDevil (`tests/e2e/fakepower.py`, Python with Gio; the app's system bus is pointed at the session bus, so the machine's own services stay out). It also takes the pictures.
- All pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable), the full `renderer.timepiece` included.

## Open points

- **Icons:** Ember has `tt-keyboard`, `tt-sun`, `tt-phone`, `tt-tablet`, `tt-gamepad`, `tt-headphones`, `tt-watch`, `tt-audio`. Missing, Breeze stands in: a mouse (`input-mouse`), a pen (`input-tablet`), a touchpad (`input-touchpad`), a remote (`input-remote`), a generic battery (`battery`), and a Keep awake glyph (it uses `tt-sun` now, Brightness's). For the icon thread.
- The pictures are from a podman image without the Ember icons installed, so the band shows letters.
