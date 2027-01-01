# `keyboardshow` goes by when KWin moved the focus, not by the order on the bus (2026-12-31, branch `fix/keyboardshow-order`)

The e2e case `keyboardshow` (#216) could fail although The Timepiece was right. Only the test changes. It had not failed in CI; the flaw turned up while a similar one in tick-tock-context-pies' `keyboard` case was looked into (tick-tock-context-pies#167).

- **The flaw:** the case took the order of two messages on the bus for the order in which things happened: KWin's script saying that the app has the focus, and Show's `forceActivate`. They come from two programs, and KWin writes its calls in a thread of its own. When that thread ran late, the request reached the bus first: in one timed run KWin had moved the focus 7.0 ms before the request, and its message came 9.8 ms after it.
- **Change:** KWin's script puts its own time in the message (`App_<ms>`), and the case sorts by that against the time `dbus-monitor` read the request. Both are the wall clock.
- **Equal milliseconds are in order:** `Date.now()` is rounded to the nearest millisecond (measured on Qt 6.10 and 6.12: up to 0.5 ms early or late), so a move can be stamped just after the request that followed it. Each move counts 0.5 ms earlier. That covers the rounding exactly.
- **What it still catches:**
  - A request before the app has the focus. Without the wait the request is only a few milliseconds early, so one less than 0.5 ms early, or one the monitor read late, can pass. The case asks four times, and every run failed.
  - A focus that moves on, before or after the request.

| `keyboardshow`, Ubuntu 26.04 (KWin 6.6) | Old check | New check |
|---|---|---|
| KWin's D-Bus thread slowed (nice 19, on a core shared with three busy loops) | 6 of 20 passed | 20 of 20 passed |
| Without #216's line in `Timepiece.qml`, no load | – | 0 of 4 passed |
| The same, the thread slowed | – | 1 of 10 passed |
| Show does not wait for the app to have the keyboard, no load | – | 0 of 4 passed |
| The same, the thread slowed | – | 0 of 10 passed |

The one pass without #216's line was right: by KWin's own record, the clock did not take the keyboard back in that run.

The whole suite once: 79 of 79 on Arch (KWin 6.8), 77 of 78 on Ubuntu 26.04 (KWin 6.6), with `keyboardshow` passing on both. The one failure was `renderer.timepiece`, which this change does not touch (first open point). KWin 6.7 was not run here.

Open points, both in `renderer.timepiece` on Ubuntu 26.04, on a busy computer, and not looked into further:
- `shapesMoveTogether` failed once in the suite: "minimal, bottom-center: fold: the outline jumps (0 frames between, the largest step 0)". The test passed when run again.
- In another run of the same test, glibc stopped it with "double free or corruption (!prev)" as `cleanup()` deleted the scene: `ControlHost` → `DialController` → `DialModel::~DialModel()` → `Binding::unsubscribe()` in tick-tock-controls (f5a80d3). That is where it was noticed, not necessarily where the memory was damaged. QtTest's crash handler then hung, so the test never ended.

Interface needs: none.
