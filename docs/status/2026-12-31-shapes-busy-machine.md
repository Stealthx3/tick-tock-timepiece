# `shapesMoveTogether` does not judge what it could not see (2026-12-31, branch `fix/renderer-heap`)

`RendererTest::shapesMoveTogether` failed once in a local run on a busy machine: "minimal, bottom-center: fold: the outline jumps (0 frames between, the largest step 0)". Only the test changes.

- **The cause:** the fold lasts 160 ms in this test, and the test looks at it about every 6 ms. On a starved CPU the process stands still for longer than that: the first `setWindows` call alone took 189 ms and 192 ms in two runs, and the fold was over before the first look. With no added load there are 21 or more looks at the outline on its way, 13 ms apart at most.
- **Change:** the test times the gaps between its looks, the change itself included. After a gap of more than 40 ms, too short for a step of 0.6 in the shortest fold, it does not judge the outline's steps and says so in the log. Everything else is judged as before.
- **What it still catches:** with the fold cut to 1 ms in `Timepiece.qml`, it fails with 12 problems, and no gap is excused.

| `shapesMoveTogether`, Ubuntu 26.04 | Before | After |
|---|---|---|
| No added load | 2 of 2 passed | 2 of 2 passed |
| 24 busy loops on the same two cores: runs with an outline reported as jumping | 1 of 1 | 0 of 3 |

**Open:** under that load, two of the three runs after the change still failed on another check, as one did before it with a single core: for one frame on the way to or from the wide digital face, the date's "28" lies over "SAT". It was not seen without added load, and it is not looked into here.
