# 2026-12-24 · e2e trayrules: kded6 holds the watcher first (fix/trayrules-e2e-wait)

**Status:** ready for review. The e2e case `trayrules` failed every run in the whole-shell podman image (check `shows-without-them`: the test tray app's icon was not there). It already failed on main before round 43's changes (fe99dfb), and it passed in round 32.

## Cause

- The case restarts The Timepiece three times while the test tray app keeps running. At the first start The Timepiece became the tray's watcher (`org.kde.StatusNotifierWatcher`), because nothing else held it yet. kded6 is started on demand during the run, and it queued for the same name. When the first Timepiece quit, kded6's watcher took the name over with no items, and the test app's item never reached the next Timepiece. So steps 2 and 3 had no tray item at all. Step 2 passed only because "hidden" and "missing" look the same.
- A Plasma session is not like that: kded6 holds the watcher before The Timepiece starts, and The Timepiece only shows its items.

## What changed

- `trayrules` starts kded6 first, where it is installed, and waits until kded6 holds the watcher, as in a session. Step 3 waits for the icon, as step 1 waits for the item, instead of a fixed second.

## Tests

- e2e `trayrules` passes twice in a row in `ticktock-dev:arch-plasma`, run from the whole-shell build. The other 74 Timepiece tests passed on main in the same image.

## Open point

- When The Timepiece is itself the watcher and quits, as on a desktop with no kded6, the tray apps it had are not handed on. That is untested and not changed here.
