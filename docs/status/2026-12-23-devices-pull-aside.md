# 2026-12-23 · Removable devices e2e: the stick's pull goes aside (fix/devices-e2e-r42)

**Status:** test fix, ready. No change to the app.

## What failed

Round 42's pins (Stealthx3/tick-tock-shell#146) failed `tick-tock-timepiece.e2e.devices` on all three Plasma legs: `pull-removes`, `safe-to-remove` and `pulled-notice-once`. The case never passed in a whole-shell build. It fails the same way at #194's own merge (`d039e9c`), with or without tick-tock-pie-engine#134, and #195 and #196 change nothing here. The Dell's runs on 12-22 were made before the pulls were added, with a tick-tock-themes module from 12-15.

## Cause

The test, not the app. With several devices, the USB stick's actions open as a round pie of two slices about 235 px above the bottom edge: Open on top, Safely remove the lower half. `pull()` dragged straight away from the center through the slice, which here is straight down. The notch is the rim plus 150 px (tick-tock-controls' `PullSettings`), about 320 px from the center, so the pointer stopped at the screen edge short of it and the pull was let go early. Nothing ran.

The other two failures follow from that:
- The stick never read "Safe to remove".
- Unplugging it later counted as "pulled out while mounted", so there were two notices instead of one.

"Couldn't open" in `safe-to-remove` is the SD card's failed mount from the earlier step, which is expected. The open action did not fire.

A user pulls in any direction: `PullModel` measures the pull from the center, and the slice turns toward the pointer. So the app is right, and the drive's pull, which faces a side with room, already worked.

## Change

`tests/e2e/session.sh`: a new helper, `outward_room`. It moves away from the center like `outward`, but where that would leave the screen it turns, by up to 90°, toward a side with room. The devices case's `pull()` uses it. `outward` itself and its other callers are unchanged.

## Checked

Whole shell at #146's pins in `ticktock-dev:arch-plasma-triage` (Plasma 6.8.4, Qt 6.12), headless nested KWin. Without the change, the same three checks fail as in CI. With it, all 21 checks pass.
