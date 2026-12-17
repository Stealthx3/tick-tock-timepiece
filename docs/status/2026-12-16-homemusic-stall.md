# The test `e2e.homemusic` no longer stalls (2026-12-16, branch `fix/homemusic-stall`)

## Done

- **Seen:** in tick-tock-shell's CI (Ubuntu 26.04, job 153945651083) the case stopped after `player-gone` and ran into its 150 s limit.
- **Where it hung:** in the second `kbuildsycoca6`, which waited for the lock of KService's database. Steps 1 to 4 of the case repeated, 8 at a time: in the `ubuntu-plasma` container 15 of 57 runs were held up there, for 3 s to 134 s; in `arch-plasma` 25 of 48, 12 of them until the limit.
- **Cause, in the test:** the case set `XDG_CURRENT_DESKTOP=KDE` for its own programs only, tick-tock-home among them, after KWin had started without it. Both share one database, and which `mimeapps.list` files belong in it depends on that variable (`KMimeAssociations::mimeAppsFiles()`). So each took the other's database for out of date, built its own and told the other, up to 2,600 times in one run. `kbuildsycoca6` asks for the lock only now and then, and could wait for minutes.
- **Fix:** `run-e2e.sh` starts KWin with `XDG_CURRENT_DESKTOP` and `XDG_MENU_PREFIX` for this case, as `startplasma` does, so KWin and every program the case starts agree. Not the session bus: given the variable, it started Arch's KDE portal for the programs that asked, and that held The Timepiece's start for the whole run.
- **A second fault, in the shell (`HomeLink`):** The Timepiece asked tick-tock-home what it offers when home appeared on the bus, waited 1 s, and never asked again. A home whose start held its event loop longer (1.5 s on Arch, where the portal is there) left the clock with the placeholder home pie until home started anew: `fan-from-home` failed in the first run of a fresh container. Now a home that does not answer is asked again every 0.5 s, up to 20 times. Test: `host.home-link`, `aBusyHomeIsAskedAgain`.
- **And in the case:** it waits until The Timepiece has heard from home before the first click. In a fresh container that took longer than `start_app` waits.
- **After all three:** 200 of 200 runs passed in `arch-plasma`, the first of each lane in a fresh container among them, and 200 of 200 in `ubuntu-plasma`. `kbuildsycoca6` never took longer than 0.2 s. The whole suite of this project passed on Arch (62 of 62), with #176 merged in too.
- **Failure output, every case:** each result line ends in the time since the session started. Five seconds before the limit the session's processes are listed with their age and what they wait for. `homemusic` also says what it does between its checks, and prints `home.log` and `sycoca.log`.

A Plasma session sets both variables before KWin starts, so there its programs agree.

## Open points

- None.

## Interface needs

- None.
