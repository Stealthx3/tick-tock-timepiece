# Patches waiting for upstream

The standing rules allow a temporary patch here only while its change is an upstream merge request, linked below (KDE foundations, pp. 9 and 11). Nothing in The Timepiece builds from this folder: The Timepiece works around the issue on its own (a key surface it unmaps), so it does not depend on the patch.

| Patch | Project | Merge request | State |
|---|---|---|---|
| `kwin/0001-layershell-give-the-keyboard-back.patch` | KWin, against master (made on 3835565) | Being filed by the maintainer under their own KDE account (decision 47, 2026-12-01); link it here once filed. The bug and MR text are in `kwin/0001-layershell-give-the-keyboard-back.md`. | **Drafted; built and tested** (2026-12-01): applies to master 63ea98b; on `Plasma/6.8`, KWin's layer-shell test passes whole, the new case included. Details in `docs/status.md`. |
| `kwin/0001-layershell-give-the-keyboard-back-plasma-6.8.patch` | KWin `Plasma/6.8` | — | The same change on the release branch (`wantsInput()` there), for building it in the lab. |
