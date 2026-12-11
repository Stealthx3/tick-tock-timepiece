# Cross-repo follow-ups after the fix pass (2026-12-11, branch `chore/cross-repo-followups`)

Integration's three follow-ups for every component, in one PR.

## 1. QT_NO_CAST_FROM_ASCII everywhere

- The top-level `CMakeLists.txt` now defines `QT_NO_CAST_FROM_ASCII`, `QT_NO_CAST_TO_ASCII` and `QT_NO_URL_CAST_FROM_STRING` for every target, tests included. They were already on: `KDECompilerSettings` sets them, with the rest of its Qt definitions, at this project's ECM level (6.13). Naming them keeps them on however the project is included.
- **The defines cannot catch timepiece#125 on Arch.** From Qt 6.9, `QString::arg()` takes a `QAnyStringView`, which accepts a char array or a `const char *` with `QT_NO_CAST_FROM_ASCII` defined. Checked on the Dell (Qt 6.11.2): `.arg("lit")`, `.arg(const char *)` and `.arg(char[])` all build with the define. Qt 6.8 (Debian 13) rejects them.
- So `tests/no-char-arg.sh` checks the sources, as ctest `tick-tock-timepiece.source.no-char-arg`. It flags a string literal (not `u""`), and char data (`qPrintable`, `qUtf8Printable`, `data()`, `constData()`, `toUtf8()`, `toLatin1()`, `toLocal8Bit()`, `c_str()`), given to `arg()`. `tick-tock-timepiece.source.no-char-arg-finds` checks that the script finds all four kinds in `tests/data/char-arg-bad.cpp.txt`. A `char *` variable passed to `arg()` cannot be told from a `QString` by text, so Debian 13's build still has the last word on that.
- Nothing to fix in the code: every `arg()` call takes a `QString` or a number (55 files checked).

## 2. Settings whose notification is lost

- The host followed `[Timepiece]` (placement, face, Always show, size, order, move modifier, speed), `[Layouts]`, `[Animation]` and `[Notifications] HideDelay` in `ticktockrc` only when KConfig's `ConfigChanged` arrived. `kwriteconfig6 --notify`, or any writer that exits straight away, can lose that signal (tick-tock-table#117). The Timepiece then kept showing the old values. Worse, a pick in the Timepiece pie (Always show, Order) started from the stale list and wrote it back over the change.
- Now one function reads the file again and applies only what differs from what is shown. The watcher calls it. So does the new QML signal `fanOpening(kind)`, emitted at the top of `openFan` before any fan reads a setting. The notification hide delay's dial rereads there too (`HideDelayBinding::reread`, which emits only on a change). A reread that finds something logs `ticktockrc changed with no notification heard: <properties>`.
- The e2e's `setting` helper never used `--notify`: it writes, then sends `ConfigChanged` with `gdbus emit`, which waits until the signal is out. It is unchanged.
- e2e `show` adds a write with no notification at all (Face and AlwaysShow). It checks that nothing changes, that the next fan shows the new values, and that exactly one reread finds anything: a second fan, and the earlier ones, find nothing new.

## 3. Status entries per PR

- From this PR on, each PR adds its own `docs/status/<YYYY-MM-DD>-<short-branch>.md`. `docs/status.md` keeps its header, a line pointing here, and its older sections, unmoved.
- `CLAUDE.md`'s status lines now describe this convention (maintainer, 2026-12-11, `Decisions-answered-2026-12-01.md`); no other line of it changed.

## Open points

- None new. The motion for an icon arriving in, or leaving, a band is still open (`docs/status.md`, "The icons in a band are kept by key").
