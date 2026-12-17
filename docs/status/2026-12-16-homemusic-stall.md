# The test `e2e.homemusic` no longer stalls (2026-12-16, branch `fix/homemusic-stall`)

## Done

- **Seen:** in tick-tock-shell's CI (Ubuntu 26.04, job 153945651083) the case stopped after `player-gone` and ran into its 150 s limit.
- **Where it hung:** in the second `kbuildsycoca6`, which waited for the lock of KService's database. Repeated in the `ubuntu-plasma` container, 8 at a time, 15 of 57 runs were held up at this step, for 3 s to 134 s (5 of them still were when the series was stopped).
- **Cause, in the test:** the case set `XDG_CURRENT_DESKTOP=KDE` for its own programs only, tick-tock-home among them, after KWin had started without it. Both share one database, and which `mimeapps.list` files belong in it depends on that variable (`KMimeAssociations::mimeAppsFiles()`). So each took the other's database for out of date, built its own and told the other, up to 2,600 times in one run. `kbuildsycoca6` asks for the lock only now and then, and could wait for minutes.
- **Fix:** `run-e2e.sh` sets `XDG_CURRENT_DESKTOP` and `XDG_MENU_PREFIX` for the whole session of this case, KWin too, as `startplasma` does. After it, 480 of 480 runs passed at the same load, and no `kbuildsycoca6` took longer than 0.1 s.
- **Failure output, every case:** each result line ends in the time since the session started. Five seconds before the limit the session's processes are listed with their age and what they wait for. `homemusic` also says what it does between its checks, and prints `home.log` and `sycoca.log`.

## Not a fault of the shell

A Plasma session sets both variables before KWin starts, so its programs agree. Nothing in The Timepiece or tick-tock-home changed.

## Open points

- `HomeLink` asks tick-tock-home what it offers when home appears on the bus, waits at most 1 s, and does not ask again. A home too busy to answer then leaves the clock with the placeholder home pie until home starts anew. That is the likely reason why 7 of the 57 runs, all of them the first of a series, opened the placeholder; it did not happen again after the fix.

## Interface needs

- None.
