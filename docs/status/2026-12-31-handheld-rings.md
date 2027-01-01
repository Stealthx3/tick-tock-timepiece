# Child rings for a finger on a PC handheld (2026-12-31, branch `feat/handheld-rings`)

The fans were always opened as node chains, whatever the input matrix said. The device matrix gives a handheld's touch screen child rings.

- **A fan opened by a finger** takes the touch screen's mode from tick-tock-input (`fanMode()` in `Timepiece.qml`): child rings on a handheld, a node chain on a desktop. That holds for the home, status, Tray apps, tray app and Timepiece fans, tapped or in one stroke.
- **Opened by anything else** (mouse, pen, keyboard, D-Bus) a fan opens as it did. The input that then uses it decides its submenus.
- **`FingerPress.forget()`:** a fan that no press opened no longer takes the finger that was used before for its own.
- **The Volume and the devices' pies,** which open again when an output or a device comes or goes, keep the mode they were opened in.
- **The lists that a hold opens** (Wi-Fi, Bluetooth, Night light, Display) are the same by ring and by chain.
- **The clock with rings open:** a tap on it goes back to the first level, as with a node chain.

**Needs:** tick-tock-input with matrix format 16 for the handheld's rows; with an older one the fans stay node chains. At the screen edge the rings fit with tick-tock-pie-engine's change of the same day.

**Tests:** `renderer_test` `fansFollowTheInput`, `aPieOpenedAgainKeepsItsMode` and `fingerRingsStayOnTheScreen`. They run as a desktop in `renderer.timepiece` and as a handheld in `renderer.handheld`, which repeats the finger's holds of `2026-12-31-touch-holds.md` with the rings on.

**Open:** not tried on a real handheld.
