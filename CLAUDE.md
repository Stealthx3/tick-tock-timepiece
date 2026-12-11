# tick-tock-timepiece

The Timepiece: The clock button and its five faces, the core and bands, the status pie, tray app pies and the Tray pie, and getting out of the way: dodge, bead, sliver and behind fullscreen, across the ten placements.

Scope, dependencies, prototype and done check are in `README.md`. Design sources: Artbook ch. 4, rules 4.1 to 4.21 (pp. 81 to 102); case study pp. 46 to 50; Planning folder sketch `The timepiece.png`. Full plan: `docs/design/r1-development-plan.md` in `tick-tock-shell` (approved 29 Nov 2026).

## Standing rules (every Tick-Tock repository)

- **Design comes from the design documents, not from code sessions.** The artbook (edition 5.9 or later), the motion studies, the device and input matrix and the shell settings list are the source of truth; copies and their index are in `docs/design/` and `docs/design-sources.md` of `tick-tock-shell` (clone it beside this project, read only). A question they do not answer is raised to the project and routed to the owning document, never settled in code. Use a clearly marked placeholder while waiting.
- **Layers and direction.** Core code depends only on the C++ standard library and optionally Qt Core; renderer code on Qt 6 and KDE Frameworks; Plasma host code on Plasma's libraries and KWin scripting. Dependencies point host to renderer to core, never back (KDE foundations, p. 10).
- **No forks** of KWin, plasma-workspace, libplasma or KRunner, and **no compiled KWin plugins**. Changes needed upstream go as KDE merge requests first; a temporary patch sits in `patches/`, linked to its request (KDE foundations, pp. 9 and 11). The one known exception is the hook that opens the window pie in place of KWin's title bar menu (case study, p. 44).
- **Wayland only**, Plasma 6; supported range is the current and previous Plasma releases plus 6.6 LTS (KDE foundations, p. 12). No XEmbed (artbook rule 4.16). Never packaged as a Flatpak (KDE foundations, p. 13). **License GPL-2.0-or-later** for every file, with REUSE-style SPDX headers; copied KDE code keeps its own headers (KDE foundations, pp. 14 and 15).
- **QML first, C++ when measured.** Test in a nested `kwin_wayland` session (`--virtual` headless in CI); unit tests, QML tests and selenium-webdriver-at-spi end-to-end tests (case study, pp. 73 and 74).
- **Shared interfaces** (menu model and data format, theme format, matrix data) change only through a pull request reviewed by `tick-tock-shell`, the integration project.
- **Every Tick-Tock repository is public on GitHub** until Stealthx3 says otherwise. Never change a repository's visibility without Stealthx3's instruction. Never commit secrets: no tokens, keys, passwords, personal paths or account details; CI secrets live only in GitHub's secret store.
- Work on a branch, open a pull request, and add the pull request's own entry, `docs/status/<YYYY-MM-DD>-<short-branch>.md` (status, open points, interface needs); `docs/status.md` keeps only its header and older sections.
- **Pull requests go through the integration session.** Never merge your own pull request. When one is open, message the integration session (`tick-tock-shell`) with its link and a short summary; it reviews it, sets it to merge once the required checks on `main` pass, and tells you to continue. No human review is needed.
- **Stay in your own checkout.** Never `git checkout`, `git pull` or write files in another project's working tree: another session may be working there. Read other projects with `git fetch` and `git show origin/<branch>:<path>`, or `gh`.

## Start of every session

1. Read `docs/USAGE-PLAN.md` in `tick-tock-shell` (TOKEN-USAGE-OPTIMIZATION-STANDARD: model and effort per task, agents in `.claude/agents/`, the latest handoff), then `README.md`, `docs/status.md` and the newest entries in `docs/status/` of this project.
2. Read this component's subsection of section 5 of the plan, and the artbook rules it cites (`artbook-rules.md`).
3. Check `docs/status.md` and `docs/status/` of the projects this one depends on for interface changes.
4. Before ending, write this pull request's `docs/status/<YYYY-MM-DD>-<short-branch>.md`: what was done, what is next, open points, interface needs.

## Build and test

Set at milestone M0 by the integration session (`tick-tock-shell`, plan sections 4, 7 and 8). The layers are separate CMake targets, and dependencies point host to renderer to core only:

- `src/core`: `TickTock::TimepieceCore`, C++ standard library only (no Qt GUI, no Plasma).
- `src/renderer`: the QML module `org.ticktock.timepiece` on Qt Quick; it links the core.
- `src/host`: Plasma host code on layer-shell-qt and plasma-wayland-protocols. Off with `-DTICKTOCK_BUILD_HOST=OFF`.

Requirements: CMake 3.24, ECM and KDE Frameworks 6.13, Qt 6.8 (Core, Qml, Quick), plus layer-shell-qt and plasma-wayland-protocols for the host layer.

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON        # add -DTICKTOCK_BUILD_HOST=OFF for the Plasma-free build
cmake --build build
ctest --test-dir build --output-on-failure
# The exported package, used from outside:
cmake --install build --prefix /tmp/tick-tock
cmake -S tests/consumer -B build-consumer -DCMAKE_PREFIX_PATH=/tmp/tick-tock && cmake --build build-consumer
```

- Other projects use it with `find_package(TickTockTimepiece 0.1 REQUIRED)` (targets `TickTock::TimepieceCore`, `TickTock::TimepieceHost`) and `import org.ticktock.timepiece` in QML. The version is in `project()` in `CMakeLists.txt`; 0.x versions are compatible within the same minor version.
- In the whole shell: `tick-tock-shell` pulls this project at the commit pinned in its `version-pins.txt`. To build the shell against this checkout instead, configure `tick-tock-shell` with `-DTICKTOCK_LOCAL_SOURCES=<folder holding the checkouts>`.
- In the lab (workstation): push `tick-tock-shell` too, then for example
  `scripts/lab.sh run '../tick-tock-shell/scripts/in-container.sh arch-plasma-free tick-tock-timepiece sh -c "cmake -S . -B build-lab/free -G Ninja -DBUILD_TESTING=ON -DTICKTOCK_BUILD_HOST=OFF && cmake --build build-lab/free && ctest --test-dir build-lab/free"'`
  (images: `arch-plasma-free`, `arch-plasma` for Plasma's current release, `ubuntu-plasma` for 6.6 LTS).
- CI (`.github/workflows/ci.yml`): `plasma-free` (core and renderer with no Plasma installed) and `with-plasma` (the host layer), both on Arch Linux containers; `reuse.yml` runs REUSE lint. Every change runs both.

## Workstation standards

The masters are in `tick-tock-shell/docs/standards/`; their scripts are copied verbatim into `scripts/` and are never edited per project.

- **Testing (Dell first; VM-LAB-STANDARD as fallback):** test on the Dell (`SSH_AUTH_SOCK= ssh ticktock-dell`, outside the sandbox) whenever it is reachable (the maintainer, 2026-12-04): build in `~/tt-work/<project>` with `CMAKE_BUILD_PARALLEL_LEVEL=2`, in nested or headless KWin only, and never touch its `/usr` install or the maintainer's session (only the integration session rebuilds it). When the Dell is unreachable, use the lab guest through `scripts/lab.sh` (see `tick-tock-shell/docs/LAB.md`). Cloud sessions run the build commands directly.
- **PII (PII-REDACTION-STANDARD):** nothing may identify the maintainer or their machines. Commit as the public identity in `.pii-redaction.json`; after a fresh clone run `node scripts/pii-scan.mjs install-hooks`. Scan with `node scripts/pii-scan.mjs scan` before every push or publish.
- **Phone alerts (PHONE-ALERTS-STANDARD):** hooks are installed in `.claude/settings.json`; check with `node scripts/phone-alerts.mjs check`.
- **Progress (PROGRESS-BAR-STANDARD):** the release 1 progress page is generated from `tick-tock-shell/docs/PLAN.md`; only the integration session ticks it and republishes the page.
