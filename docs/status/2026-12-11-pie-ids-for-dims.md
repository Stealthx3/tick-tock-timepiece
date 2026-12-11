# What a Timepiece pie dims is recorded under its pie id (2026-12-11, branch `fix/pie-ids-for-dims`, needs pie-engine#111)

- pie-engine#111 (LW-40) records what a live pie draws dimmed, for the Pies settings preview. The record is kept under the controller's `pieId`, else under the menu's root id. The Timepiece's root ids differ from the ids System Settings knows its pies by: the status menu's root is `status` (pie `timepiece-status`), and the Timepiece pie's root is `tray` (pie `timepiece`).
- `openFan` now sets `pie.pieId` before each summon: `timepiece-status` for the status menu, `timepiece` for the Timepiece pie, and empty (the root id) for every other menu. The engine records those only where a descriptor has the id, so the indicator, list, pad and tray app menus are not recorded.
- The placeholder home menu sets `recordDims: false`, so it never replaces the home pie's record. tick-tock-home's own menu, drawn here, is still recorded: it is the real home pie.
- An engine before #111 has neither property; the assignments are skipped there.
- The renderer test now runs with its own `XDG_DATA_HOME` and `XDG_STATE_HOME`, so no pie it shows can write the record of the machine's user.
- Test: renderer `dimsRecordedUnderThePieId`. Every id, wrong ones included, gets a descriptor. It opens the placeholder home menu, then the status pie, then the Timepiece pie. It checks that the only records are `timepiece` and `timepiece-status`, that the Timepiece pie's Notifications ring has `delay` dimmed (no binding in the test), and that `recordDims` is back on after the placeholder.
