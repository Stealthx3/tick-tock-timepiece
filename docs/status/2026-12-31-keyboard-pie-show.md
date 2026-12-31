# The keyboard pie's Show brings the keyboard up after a mouse press (2026-12-31, branch `fix/keyboard-pie-show`)

The keyboard pie's Show keyboard did nothing in two cases. Both were found while building the text pie's Show keyboard (tick-tock-context-pies#164) and the session watcher (tick-tock-input#65), part of the on-screen keyboard work the maintainer approved on 2026-12-31.

## Done

- **Causes** (`src/host/onscreenkeyboard.cpp`, confirmed in KWin's sources at v6.6.7, Plasma/6.7 and v6.8.0):
  - In a text field, Show set `active` to true and called `forceActivate()` only in apps without input method support. `active` adopts the input method context, but KWin allows the panel only when `shouldShowOnActive()` agrees: the last input was touch or pen, `KWIN_IM_SHOW_ALWAYS=1` (6.6), or mode 2 (6.7 and later). After a mouse or controller press nothing came up.
  - On KWin 6.6 the keyboard's program runs only while `enabled` is on. tick-tock-input's watcher turns it off while a hardware keyboard is connected, so Show did nothing at all there.
  - The pie holds the keyboard when Show runs: the pie runs its choice while it is still open, and the key catcher, a surface with exclusive keyboard, is mapped for as long as the pie is open. KWin ties a show request to the window that has the keyboard focus at that moment, and drops the request when focus moves on (`InputMethod::setTrackedWindow()`). Even a correct request would have attached to the key catcher.
- **Fix:**
  - **Calls `forceActivate()` everywhere**, as Plasma's lock screen button does: in a text field the keyboard comes up there, elsewhere as a plain keyboard.
  - **Waits for the keyboard focus to come back:** Show runs once no window of The Timepiece has the keyboard focus (`afterKeyboardLeft()`). It waits up to 3 s, so that if the pointer rests on the clock or a status band as the pie closes (they keep the keyboard for the zoom keys until the pointer leaves), it still goes ahead.
  - **Turns on what forceActivate() needs, by KWin version, for as long as the keyboard is up:**
    - **6.6:** turns `enabled` on first and back off once the keyboard is hidden. `available` doesn't follow `enabled`, so the item stays offered.
    - **6.7:** sets `mode` to 2 first and puts the earlier mode back once the keyboard is hidden.
    - **6.8:** writes nothing. `forceActivate()` shows the panel in any mode (KWin commit `ebb2ab8d02`, in v6.8.0 and the 6.7.90 betas).
    - Both writes go out on the same connection as `forceActivate()`, so KWin applies them first.
  - **Tells 6.7 from 6.8 by KWin's version:** their D-Bus interfaces are identical. The version is read once per KWin start, from the "KWin version:" line of `org.kde.KWin` `/KWin` `supportInformation()`, and only where KWin has `mode`. If the version can't be read, Show behaves as on 6.7.
  - **Puts it back:** a setting Show changed goes back once the keyboard is hidden, or after 10 s if the keyboard never came up.
  - **Leaves other changes alone:** if someone else changes the setting meanwhile (the watcher, System Settings), the change is theirs and nothing is put back.
  - **"When it comes by itself" keeps showing the person's own mode** while Show has KWin in mode 2. A choice made there while the keyboard is up stands, and nothing is put back over it.
  - The host now also listens for `enabledChanged`, so it follows the watcher on 6.6.
- **Tests:**
  - `host.onscreen-keyboard`: stand-ins in the shapes of KWin 6.6, 6.7 and 6.8, plus its version.
    - **6.6:** `enabled` off → on, the keyboard is shown, then off again when hidden by Hide or by KWin. The item stays offered. With `enabled` already on, nothing is written.
    - **6.7:** mode 2 for as long as the keyboard is up, and the pie keeps showing mode 1. A choice of Never made meanwhile stands. A mode changed elsewhere is left alone. Already in mode 2, nothing is written. A keyboard that never comes up gets its mode back after 10 s.
    - **6.8:** no write to `mode`.
    - The version line test covers 6.6.7, 6.7.6, 6.7.90, 6.8.0, 6.10.1, 7.0 and a missing line.
  - New `host.keyboard-left` (offscreen; Qt's private `QWindowSystemInterface` stands in for the compositor): Show waits while the pie has the keyboard and runs once when it lets go, exactly once. It runs at once without the keyboard, runs after the timeout when the pie keeps the keyboard, and never runs once its owner is gone.

## Open points

- **6.6 limit:** after a mouse press the panel comes up only if KWin was started with `KWIN_IM_SHOW_ALWAYS=1`, as the Tick-Tock session's KWin drop-in starts it. In a plain Plasma 6.6 session nothing else can be set.
- **Not yet on hardware:** a real Plasma Keyboard on 6.6 in the Tick-Tock session, and on 6.7 or 6.8.
- **If The Timepiece quits** while it has changed `enabled` or `mode`, the change stays until the watcher or the person changes it.

## Interface needs

None.
