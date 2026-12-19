# A switch in a long tray menu shows one state (2026-12-18, branch `fix/tray-switch-in-more`)

Round 37. With tick-tock-context-pies' new rule (its `docs/decisions.md` 26), a tray menu of more than eight entries is a pie of the most common ones and More, the reel of all of them. A switch that is on the pie is in More as well, as two items of the menu document. The pie engine flips the one that was chosen; the other showed the old state until the menu opened again. The app always had the right one.

- **The fix:** when a switch in a tray app's pie is flipped, the other items of that menu that run the same action get the new state too (`showSwitchEverywhere()`, through the engine's `setChecked()`).
- **Tests:** `renderer` `aSwitchInMoreToo`, both ways.

Open points: none. Interface needs: none.
