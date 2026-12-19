# An open tray app's pie follows its menu (2026-12-19, branch `feat/tray-pies-follow`)

tick-tock-context-pies' `ShowTrayMenu` follows a tray app's menu while its pie is open. The Timepiece opens its tray fans itself, so they stayed as they had opened. Now they follow too (rule 2.23), with the same code. A label, an icon, a check or an entry switched on or off shows in the open pie; no slice moves, comes or goes. An entry that is gone is dimmed, a new one waits for the next opening.

- **One version of the rules.** `TrayHost` uses `MenuWatch`, `followMenu()` and `setSwitches()` from `TickTock::ContextPiesHost`, which knows a renamed entry again, keeps a Quit or an entry that erases pulled, and paces the readings (one at a time, every 300 ms at most).
- **From the host to the pie:** `menuChanged(id, json, slices)`, and the pie engine's `setItem()` for each slice. The engine keeps the aim, and a slice that is open or being pulled waits.
- **Only while the pie is open.** The watch starts just before the menu is read, so nothing is missed, and goes when the pie closes, when another pie takes its place, or when none opened. Slots are read from the slot memory and not written.
- **The person's own flip** counts as what the pie shows (`menuSwitched()`), so an answer already on its way does not flip it back.
- **Without `TickTock::ContextPiesHost`** nothing changes: the pie stays as it opened.
- **Tests:** `renderer` `aTrayAppsMenuIsFollowed`; e2e `traylive`: a label under the pointer; an icon, a check, an entry off, gone and new; the person's flip; Quit and Clear history renamed and still pulled; a hundred changes a second, with a pull in the middle and one press held from the icon to a slice; nothing read once closed. With this project's own reader it checks that the pie stays as it opened and reads nothing. New D-Bus test hooks: `SliceStates`, `SliceIcon`.
- **Runs** on the Dell, nested: all 62 tests of this project in the whole shell's build, with tick-tock-context-pies' branch; and, built alone with its own reader, `host.*` and the e2e cases `tray`, `traylive`, `peek`, `trayrules`, `trayband` and `plasmatray`.

## Open points

- The hub's title and status line stay as they were when the pie opened, as in tick-tock-context-pies.
- This project's own DBusMenu reader does not follow.

## Interface needs

- **tick-tock-context-pies:** `followMenu()`, `around()` and `setSwitches()` in `src/host/latecontent.h` (its branch `feat/share-menu-following`), so it goes in first. An older one does not build with this.
- **tick-tock-shell:** both in the same pin bump.
