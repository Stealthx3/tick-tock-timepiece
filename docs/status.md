# Status

Per-PR entries are in docs/status/, newest first by file name.

## Start here: handover of 2026-12-16

For the next session on The Timepiece. Everything up to #173 is merged; no pull request is open. Open points and interface needs are further down, under those headings; this section has what is next and what is easy to get wrong.

### Next: study 5 of the animations plan (round 32)

The maintainer approved eight motion studies on 2026-12-16; number 5 is The Timepiece's. Its times and curves are on the animations thread's study page: ask the integration session for it before building. With effects off everything happens at once, as today.

1. **A tray icon leaves.** Today it is gone, and the band is shorter, in the next frame. Proposed in the audit: the leaving icon fades (240 ms, as icons arrive) and the others slide together.
   - `BandIconModel` (`src/renderer/bandiconmodel.*`) removes a gone icon's row at once, so nothing is left to fade. The row has to stay until its fade is over, take no clicks and not be read by a screen reader meanwhile, and come back to life if the same key returns before that.
   - The band's length and each icon's place come from the icon list, in one step with no motion (LW-35). The centered bands share the icons evenly (rule 4.8), so one icon leaving can move another across the clock, and the clock's bands change length on both sides.
   - Since #167 all icons are one set for both bands, and an icon that stays is never made anew: the audit's other find, Bluetooth fading in as if new, is fixed by that (renderer `iconsCrossTheClock`). To be confirmed on screen.
2. **The clock's ring and hint under the pointer** appear and go in one step; the icons beside them fade. The audit proposes the icons' 240 ms and notes that the studies light the overview button's and the icons' rings in 120 ms.
   - The ring is the plate's border in `ClockFace.qml` (`hovered`): amber and 2 wide, but on the digital bead 1 wide in the text's colour, as its minutes lie at the rim. The hint is `clockTip` in `Timepiece.qml`, after 600 ms.

### Also open

- Not explained: `renderer.timepiece` once stood still for an hour in a container (2026-12-16, 11 s of CPU used), and not in the runs since. If it happens again, take its stacks before ending it.
- Not tried on NVIDIA, nor with a real screen turned off (#169).
- For the artbook: the standing wide face, the five beads, and AM and PM. The maintainer decided all three from pictures; no plate shows them.
- The "In full screen" switch in Tray settings has the control style's colours; plate p. 98's is amber when on.

### How the clock is put together

- **Where it is and how long its parts are:** the core's `Parts` (`src/core/placement.h`), one property on the controller, written as a whole and never worked out from the controller's own answers. That was the binding loop of #163.
- **Every change of place or shape** is one transition, `pose` in `Timepiece.qml`: the outline, how far it is folded (`bead`) and which face shows (`faces`). `ClockFace.qml` draws from those numbers (`fold`, `weights`) and starts no transition of its own for them, so plate and contents agree in every frame. The table of every animation against the five faces is in `docs/status/2026-12-16-face-motion.md`.
- **The time** is written by one object, `TimeFormat.qml`, for the faces, the bead's length, the screen reader and the schedules. `src/host/plasmatime.*` follows Plasma's files.
- **What costs frames:** nothing may run while nothing happens. Seconds are followed only where the second hand can be seen (`secondsSeen`); e2e `idle` counts the frames.
- **Controls in Tray settings** are drawn whole here. Plasma gives the host Breeze's control style, and a style's own text does not survive a background of ours.

### Testing: what is easy to get wrong

- A whole run takes about 20 to 30 minutes. Compositing cases need a render device; in a container also `--cap-add SYS_NICE`, or KWin does not start.
- The e2e cases run without motion unless they set `TT_MOTION_ARGS`; a fault in an animation does not show without it.
- Anything that writes the time depends on the machine's region: give the test its own (`timeLocale`, `SetNow`, e2e `timeformat`).
- The shell's job without Plasma runs the renderer test on Arch's newest Qt; this project's own CI does not run it. Try a change to pointer tests there too.
- In a test, never move the pointer twice to the same pixel and expect a move (#173).
- KWin's virtual screen cannot be turned off; `idle` pauses the nested KWin instead.
- `XDG_CURRENT_DESKTOP` is the same for every program of a session, KWin too: set it in `run-e2e.sh`, not in the case. Otherwise KWin and the programs build KService's database over each other without end (`docs/status/2026-12-16-homemusic-stall.md`).
- A case that fails shows a time with every line, and one that nears the 150 s limit lists its processes.
- Useful D-Bus properties for tests: `Frame`, `FramesDrawn`, `ClockRect`, `Footprint`, `ClockText`; methods `SetNow`, `SetReleaseVelocity`, `Snapshot`.

## The icons in a band are kept by key (2026-12-10, branch `fix/band-icons-keyed`, after #139)

- The icons' Repeater had the icon list itself as its model. Every status tick, tray change or rule rebuilt every icon in the band, which dropped their hover and animation state and cost frames.
- Now each band's icons come from `BandIconModel` (`src/renderer/bandiconmodel.h`, Qt Core only). Timepiece.qml gives it the band's list, and it inserts, removes and moves only the icons whose keys came, went or moved. The rest it updates in place (`dataChanged`). The delegate reads `entry`, not `modelData`.
- An icon that comes into a band that is already built fades in. **PLACEHOLDER:** no motion study covers an icon arriving, so it uses 240 ms (the hover outline's 120 ms, shown doubled) times the motion scale. **Open point for the motion studies:** how an icon arrives in, and leaves, a band.
- Tests:
  - `tick-tock-timepiece.renderer.bandiconmodel` (no QML, runs in CI) checks with `QAbstractItemModelTester` that the same list again changes nothing, one icon's state is one `dataChanged`, one that comes is one insert, one that goes is one remove, and a reorder is moves only.
  - Renderer `iconsKeptByKey`, at an aligned placement: the microphone goes live in place, battery fades in while volume, microphone and network keep their delegates and stay fully shown, and battery then goes with the rest kept.

## The bands are built once (2026-12-10, branch `fix/folds-stale-band`)

- The Dell recorded a core of the renderer test at 05:00: `foldsAsOneObject` crashed in `QQuickItem::height()` on the band it held. The bands' Repeater had a model built from the icon lists (`[{ key, icons: root.beforeIcons }, ...]`). Any change to a status, a tray app or a visibility rule (`setWindows` included) gave it a new array, and it destroyed and rebuilt both bands, with any press, hover or reference held to them.
- Now the model is the two sides only (`["before", "after"]`), and each band reads its icons through `bandIcons`. Only the icons inside a band follow the lists.
- Tests: the new `bandsOutliveIconChanges` holds both bands while a glyph comes and goes and windows change. `foldsAsOneObject` holds its items as `QPointer`s and checks them after each wait, so a rebuild fails the test instead of crashing it.
- The icons inside a band were still rebuilt on every change; see the next section (integration, 2026-12-10).

## The intended test crash leaves no core and no DrKonqi (2026-12-10, branch `fix/crash-no-core`)

- `e2e.crash` faults the host on purpose four times: the first crash, two restarts, and the crash the restart-loop guard keeps down. Each run used to make itself undumpable only just before the fault, in `CrashForTests`. Now every run, restarts included, starts under `ulimit -c 0`, with `KDE_DEBUG=1` and with `timepiece-no-core` preloaded. That is `tests/e2e/no-core.c`, copied from tick-tock-table#114: it sets RLIMIT_CORE to 0 and `PR_SET_DUMPABLE` to 0 before `main`. `ulimit -c 0` alone is not enough: with the pipe to systemd-coredump, the kernel ignores RLIMIT_CORE, and each entry there starts DrKonqi's notification in the maintainer's live session.
- Before each fault the case checks that the run logged the preload's line, and that its `/proc/PID/status` is root's when the test is not run as root. Where systemd-coredump runs, it checks that `coredumpctl` has no entry for any crashed pid, or for this build's executable, since the first crash.
- The Dell's core at 05:00 today was not this case. It was the renderer test's `foldsAsOneObject`, which crashed in `QQuickItem::height()`, on a band item rebuilt under the test: fixed in the band itself (#139, the section above).

## LW-70 after pins round 19 (2026-12-10, branch `fix/lw70-host-rect`, depends on pie-engine#102)

- The live Dell check after round 19 still showed the Timepiece pie's Clock face submenu close to the clock. pie-engine#98 had opened it as a whole pie, but kept it clear of the clock's circle only, without its rim overhang, and knew nothing of the band.
- pie-engine#102 adds `Anchor::hostRect`. The Timepiece now passes `hostRect` to `summonFanJson`: its footprint, plus the clock where it bulges past the pills. A submenu of any of its fans opens as a whole pie on screen, with its rim and overhang clear of the band and the clock.
- Test: renderer `timepiecePieSubmenusClearOfTheTimepiece` opens every submenu of the Timepiece pie at bottom center and at bottom-right. Without `hostRect`, it fails for Size, Notifications, Clock face and Always show.
- Move (ten placements, more than eight) opens in the pie's place as a reel. Since pie-engine#105 (pins round 20) the engine holds in-place levels to `hostRect` too, so the reel clears the band. The test's `QEXPECT_FAIL` for it is gone: the reel is checked like every other submenu.

## After the fix pass (2026-12-10)

- **LW-35 (#133), fixed as a bug:** the bands follow a glyph that comes or goes at once, and the clock stays in the middle.
- **LW-38 (#132):** the current power profile is a checked slice (pie-engine#93); the "Current" description is gone.
- **TP-24 (#134):** the clock hand's amber is the theme's `ThemePalette.accentFill` (tick-tock-themes#102).
- **LW-11 (#135, pie-engine#99):** a fan from a band in a corner asks the engine's `PieController.fanFormFor(count)`. It keeps the quarter only when the engine answers `CornerFan` (30 degree slices, the engine's PLACEHOLDER floor), else it opens as its edge's half fan. My own 22.5 degree rule (`minSliceArc` in `placement.h`) is gone. Unchanged, as rule 4.2 and the maintainer's decisions of 2026-11-30 and 2026-12-01 say:
  - the clock's own fans stay quarter fans in a corner;
  - an edge keeps its half fan whatever the count; the engine's `Full` is not used, as the live walk found eight slices fine at bottom center.

Open point: whether the clock's quarter fan in a corner (the Timepiece pie, 7 slices) should also follow the engine's floor. It is a design question, beside the engine's own (DESIGN-QUESTIONS 28).

## Audit fix pass (2026-12-07 to 2026-12-10): done

Every finding of the audit of 2026-12-06 (`Planning phase/Audit-2026-12-06/timepiece.md`) and every live-walk item routed here is fixed and merged, #103 to #130. Each PR carries its finding IDs and its test.

The maintainer's decisions applied:
- **TP-21 (#128):** behind only while the fullscreen window is on top.
- **LW-77 (#129):** a bead not dragged by the person goes to the nearest bottom corner over a maximized or fullscreen window.
- **TP-15 (#130):** screen readers press like a click, and Meta+Alt+T opens the status pie, through a KWin script and tick-tock-input's matrix format 12.
- **TP-01 and TP-20:** the taper, the rim and the Notifications ring stay as built.

**Tests and CI:** CI runs only the core and host tests. The renderer test and the nested e2e cases run on the Dell or in the lab, with `ctest --no-tests=error`. On the Dell: the renderer test and 22 e2e cases. New cases:
- `bandedges`, `trayband`, `textaa` and `statuskey`;
- `crash`, now checking that no core dump is left.

Open points:
- **LW-47:** a click lost right after a pie closes does not reproduce in the nested session (e2e `reclick`, all variants on a scratch branch). It needs the live Dell to show it again.

Interface needs:
- **tick-tock-themes:**
  - the glyphs `tt-balanced` and `tt-performance`;
  - the label layout beside a description (LW-69);
  - the Plasma icon mapping (LW-45).
- **tick-tock-pie-engine:**
  - a file watch in `RememberedZoom` if restored files should apply live (LW-78).
- **tick-tock-home-search:** LW-04, the Table action's restart of The Timepiece.

## The Table over The Timepiece, and `--version` (2026-12-04)

- The Table's widget overlay is a full-screen LayerTop surface like ours; mapped later, it stacks above The Timepiece. Nothing changes on this side (presence stays): the fix is the Table's (a lower layer, or leaving our area). Widgets inside the desktop containment are not windows, so they do not count for dodge. By reading the code, not tried live.
- `tick-tock-timepiece --version` and `--help` now work with no display (an SSH check aborted and raised a crash report).

## The desktop plate's proportions (2026-12-04, branch `plate-sizing`)

- **Shared sizing rule** (core, `clockForScreen(width, height)` in `placement.h`): the clock is 6 % of the screen's shorter side in logical px, clamped to 44–80, times the Timepiece's zoom and Size. Logical px already carry Plasma's scale factor. The clamps are PLACEHOLDERS. 46 px at 1366×768, 65 px at 1920×1080.
- Pills 0.6 of the clock; band glyph boxes 0.78 of the pill (the line icons draw about 58 % of it), tray pictures 0.68; longer rounded taper on the band ends; no ring on recall.
- Overview button: `tt-expose` (two over one). **For themes:** `tt-overview` draws a 2×2 grid, not the plate's tiles glyph.
- Checked by eye on the Dell (nested, 1366×768 and 1920×1080).

## Per-form pie layouts (2026-12-04, branch `form-layouts`)

The status pie and the Timepiece pie take `[Layouts] <id>@fan` and `@corner` (System Settings, Fan and Half-fan tabs) through the pie engine's `applyPieLayouts()` (tick-tock-pie-engine#66). The host needs `TickTock::PieEngineCore`: present in tick-tock-shell's build; alone, pass `-DTICKTOCK_PIEENGINE_SOURCE_DIR=<checkout>`. Without it the feature and its test are left out (as in this repository's CI).

## Band pies above, and the Timepiece pie (2026-12-04, branch `timepiece-pie`)

- The home pie and the **Timepiece pie** (was the Tray pie; right-click the clock or a tray band) radiate from the clock, hubless, under the clock. Status, indicator and tray-app pies are drawn above the whole Timepiece; a click where such a pie covers The Timepiece goes to the pie, elsewhere the clock and bands still switch pies as before (open point 11).
- Renamed: the pie's name is "Timepiece", its descriptor `timepiece.json` (id `timepiece`); a stored `[Layouts] timepiece-tray` moves to `timepiece` once. The internal kind and menu id stay `tray`.
- Checked by eye on the Dell (nested; engine and themes main): status, volume indicator and tray-app hubs are whole above The Timepiece; the home and Timepiece pies show no gap round the clock at pie zoom 1 and the theme size (this also covers the hand check below). Their slice labels sit low and many truncate (pie engine or theme).
- `~/src/live` on the Dell predates pie-engine#64, so `clockFanReachesUnderTheClock` skips against it; the run above used its own engine and themes builds.
- **Interface need:** anything reading the old descriptor id `timepiece-tray` (the layout editor in System Settings) must use `timepiece`. An already installed `timepiece-tray.json` is not removed by an install.

## Clock fans reach under the clock (2026-12-04, branch `slices-under-clock`)

Fans from the clock pass `anchorRadius` (tick-tock-pie-engine#64) to `summonFanJson`: no empty hub space, the slices run behind the clock at every pie zoom. Band fans are unchanged.

- The value is the distance from the fan's apex to the clock's far edge (34 px at the theme size), not the clock's 22 px radius: the apex sits 12 px off the clock's center, and with 22 a click low on the clock closed the fan.
- Checked on the Dell (28/28) at pie zooms 0.5, 1 and 2 and two Timepiece sizes. The no-gap check is geometric; nobody has looked at it on screen yet (hand check, with themes' Ember fill).
- Also fixed: a binding loop warning on `unfold` from the one-object motion.

## Check first: does the window-management protocol report enough? (answered 2026-11-29)

**Result: yes for dodge, bead and behind-fullscreen; the sliver also needs MPRIS, because the protocol says nothing about media.** Read from `plasma-window-management.xml` (plasma-wayland-protocols 1.23, interface version 21, KWin 6.8.3), then measured in a headless nested KWin (Plasma 6.8.3) through libtaskmanager. The end-to-end tests below move, maximize, fullscreen and un-border real windows with KWin scripting, and read back what The Timepiece saw.

| The Timepiece needs | The protocol gives | Measured |
|---|---|---|
| Where each window is (dodge, bead) | `geometry` (frame) and `client_geometry` events, global coordinates; libtaskmanager's `Geometry` role | yes: moves arrive within one event loop pass |
| Maximized, not fullscreen (sliver) | `state` flag `maximized` (KWin sets it for full maximize only) | yes |
| Fullscreen (behind) | `state` flag `fullscreen` | yes |
| Borderless fullscreen (behind) | no flag of its own: a window that is not maximized and whose geometry covers the whole screen. `no_border` (v19) is reported too | yes, by geometry |
| Minimized windows ignored | `state` flag `minimized` | yes |
| Only windows now on screen | `virtual_desktop_entered/left`, `activity_entered/left`; libtaskmanager filters by the current desktop and activity | (one desktop in the test) |
| Which window is on top (the sliver's "single window") | `stacking_order_changed_2` (v17); libtaskmanager's `StackingOrder` role | yes |
| Which screen | no output per window: compare the geometry with the screen's | by geometry |
| **Playing media** (sliver) | **nothing** | from **MPRIS** instead: each `org.mpris.MediaPlayer2.*` player's `PlaybackStatus`, the process that owns its bus name, and its `DesktopEntry`, matched to the window's `pid` (v8) or app id |

Limits found:

- The protocol is privileged. KWin hands it only to programs whose desktop file lists it (`X-KDE-Wayland-Interfaces=org_kde_plasma_window_management`, installed as `org.ticktock.Timepiece.desktop`), or to anything when `KWIN_WAYLAND_NO_PERMISSION_CHECKS=1` (the tests). Inside plasmashell it would come for free.
- Matching a player to its window by process misses players in helper processes (some browsers' media services, Flatpak's D-Bus proxy). `DesktopEntry` against the app id is the fallback. Open point 6.
- Nothing in the protocol needs a KWin plugin or a patch.

## Milestone M4 (The Timepiece): merged (tick-tock-timepiece#2, with tick-tock-pie-engine#3)

Branch `m4-timepiece`. Exit check (this project's share of M4): *in the nested session the clock and a band show at bottom center, the status pie opens from the band, and The Timepiece dodges a window placed over it; end-to-end tests cover each.* Result: see "Exit check" below.

What this project adds:

- **Core** (`src/core`, standard C++ only):
  - `placement.h`: the ten placements (rule 4.8), their footprints, the clock's spot (middle when centered, corner end when aligned, rule 4.8), the order mirroring, the dodge search order (nearest first round the screen's edges, rule 4.17), and how fans from The Timepiece face: a half circle on an edge, a quarter fan in a corner (rule 4.2). Also the fan's apex on the pills' inner edge.
  - `outofway.h`: the state machine for getting out of the way:
    - behind a fullscreen or borderless fullscreen app (rule 4.20);
    - a sliver over a maximized window playing media, which a push into the edge reveals (rule 4.19);
    - home whenever the default spot is free (rule 4.18);
    - dodge to the nearest free placement (rule 4.17);
    - the bead when none is free; a click opens it in the default layout where it sits, and left alone it folds back after the re-bead delay (rule 4.18).
    - It also holds still while one of its pies is open. Time is passed in, so every rule is tested without waiting.
- **Renderer** (`org.ticktock.timepiece`):
  - `TimepieceController` (QML wrapper of the core).
  - `Timepiece.qml`: clock, core, bands, bead, sliver and the fans, with a placeholder look. The fans use tick-tock-pie-engine's `PieController`/`PieView`:
    - the clock opens the home pie as a hubless fan from the clock (rule 4.2): a click opens it and it stays open; press, drag and release chooses in one stroke;
    - the amber minute hand aims, and the hour hand hides while aiming (rule 4.1, plate p. 84);
    - the status band opens the status pie: eight statuses, left to right (rule 4.13).
- **Host** (`tick-tock-timepiece`):
  - a full-screen, top-layer layer-shell surface with no exclusive zone, whose input region follows The Timepiece. It is the whole screen while a pie is open, when the keyboard is exclusive.
  - `WindowWatcher` (libtaskmanager) and `MediaWatcher` (MPRIS over D-Bus) feed the core.
  - Behind a fullscreen app the surface is unmapped.
  - A D-Bus object, `org.ticktock.Timepiece` at `/Timepiece`, reports the state for tests and other components.
- **The engine's hubless fan** was missing, so it is proposed upstream: [tick-tock-pie-engine#3](https://github.com/Stealthx3/tick-tock-pie-engine/pull/3) (`Anchor`, `summonFanJson`, the plate past the apex). `Timepiece.qml` uses it when the engine has it, and otherwise falls back to the engine's edge fan with a hub. So this branch works against the pinned engine too.
- **Tests:**
  - core: `placement`, `outofway` (every rule above, plate p. 94's scenario);
  - renderer, offscreen, needs the engine's QML module: rests at bottom center with a status band; the status pie and the home fan open and choose; dodge; bead and fold-back;
  - end to end in a nested `kwin_wayland --virtual`: `show`, `statuspie`, `dodge`, `bead`, `sliver`, `behind` (`tests/e2e/`).

### Exit check

**Passed** in the lab on 2026-11-29: on `arch-plasma` (Plasma 6.8.3, Qt 6.12), 11 of 11 tests, against tick-tock-pie-engine's `hubless-fan` branch. Run twice; no flakes. The end-to-end cases, in a headless nested `kwin_wayland --virtual` at 1280x800:

| Case | What it shows |
|---|---|
| `show` | The clock and a status band at bottom center: the clock at x = 640, on the bottom edge, with the band beside it. The surface takes input only there. A click on the clock opens the home pie as a hubless fan from the clock (`edge-fan 270 640,756 hubless`), and a click on the far left chooses Apps. |
| `statuspie` | A click on the band opens the status pie from the band (`edge-fan 270 566,756 hubless`), with Wi-Fi to Tray apps in order. Esc closes it. A click just left of straight up chooses Volume. |
| `dodge` | A window moved over the spot sends it to bottom right, covering no window; it returns when the window goes. Plate p. 94: with a browser at the bottom right, a window dragged over the spot sends it to bottom left, clock at the corner end. It returns with reason "default free". |
| `bead` | A maximized window: the bead (the clock only, 44x44). A click opens it, and left alone (1.5 s in the test) it folds back. Unmaximized, it returns to bottom center. |
| `sliver` | A maximized window whose process plays (a real MPRIS player): the sliver, 3 px on the bottom edge. A push into the edge reveals it, and it goes when the pointer leaves. Paused, it becomes the bead. |
| `behind` | A fullscreen window: behind, surface unmapped. Windowed again, it is back and mapped. A borderless window covering the screen: behind ("borderless fullscreen"). |

Also passed:

- against the **pinned** engine (`d4cc2a0`, no hubless fan): 11 of 11, with the fans falling back to the engine's edge fan with a hub;
- on `ubuntu-plasma` (Plasma 6.6.7, the 6.6 LTS): 7 of 7 (core, renderer, and the e2e cases `dodge`, `bead` and `behind`). The image has no Qt private headers, which the test-only state commit below needs, so CMake leaves out `show`, `statuspie` and `sliver` there;
- `arch-plasma-free`, with no Plasma installed: 3 of 3 (the renderer test needs the engine's QML module and is skipped there).

**Lab limitation (affects every project's nested tests).** The lab guest runs Debian's cloud kernel, which has no DRM at all: no `/dev/dri` and no `vgem`. So the nested KWin finds no render device and never composites. It sends no frame callbacks, and a Qt client draws only its first frame. Input still works, but state that Qt sends with the next frame never applies: a new input region, or the layer-shell keyboard mode. The e2e tests set `TICKTOCK_TIMEPIECE_COMMIT_STATE=1`, a test-only switch that commits that state directly (`main.cpp`, `commitStateForTests`). The proper fix belongs to the lab (interface needs). Details and how to reproduce: the shared notes, "timepiece-lab-no-compositing".

### Needs real hardware (tick-tock-shell's checklist)

- Dodge, bead, sliver and behind against their plates (pp. 94 to 97) on a real multi-window desktop: README's "Done when". The nested tests check the decisions and the input routing, but nothing they draw is composited (lab limitation above).
- Animations at the default half-speed look: slides, fold into the bead, open the bead, the sliver, return home. The tests run with motion off.
- The sliver with real players: a browser playing video (helper-process players), mpv, Elisa, a Flatpak player. And maximized versus fullscreen video.
- Behind real games and borderless fullscreen apps, and on a second monitor (a fullscreen app on another screen must not hide it).
- A real login session, where KWin checks `X-KDE-Wayland-Interfaces` (no `KWIN_WAYLAND_NO_PERMISSION_CHECKS`).

## Tray app pies, the Tray pie and the faces: merged (tick-tock-timepiece#3)

Branch `tray-and-faces`. Needs tick-tock-pie-engine with menu format version 2 (flip slices), now on its `main`.

- **The tray** (rules 4.12, 4.14, 4.16):
  - Host: `TrayHost` reads StatusNotifierItems. It is a StatusNotifierHost, and serves `org.kde.StatusNotifierWatcher` itself when none runs (in a full Plasma session kded does). No XEmbed.
  - Bands: tray icons follow the status glyphs in the same split. A tray app shows only while it needs attention, with an amber dot, unless people set Always show; this is the shell settings list's default (`tray.h`).
  - Icons come from the icon theme (`image://icon/`), else the title's first letter.
  - A click on a tray icon activates the app (`Activate`).
  - A right-click opens the app's own menu as a fan from the icon. Its hub names the app and its status (rule 4.14).
  - The menu is read over DBusMenu (`dbusmenu.h`) and turned into a menu document. Hidden items and separators are left out, mnemonics are removed, disabled items are dimmed in place, check items become flip slices, and a choice goes back as a DBusMenu `Event`.
- **The Tray pie** (rule 4.15, plate p. 93): a right-click on the clock, or on a band holding only tray icons, opens it. It is a hubless fan of seven: Move, Size, Clock face, Always show, Order, Notifications, Configure….
  - Move and Clock face are radio groups: the slice shows the current choice, and its options open from it (rule 2.27). Move's ten placements show as a list until the reel is wired.
  - Always show has one flip slice per icon.
  - Size, Order, Notifications and Configure… stay dimmed in their slots (PLACEHOLDER: not designed or not built).
  - Placement, face and Always show are kept in `ticktockrc`, `[Timepiece]` (decision 18; formerly `ticktock-timepiecerc`).
- **The five faces** (rule 4.3, plate p. 85), in `ClockFace.qml` with a placeholder look:
  - minimal: two hands;
  - classic: hour ticks;
  - detailed: minute ticks, numerals, a second hand and the date;
  - digital: the time, with the minutes as an amber arc that folds into the aim pointer on press;
  - wide digital: time, day and date in a capsule, longer along the edge, with the clock still in the middle.
  - Every face keeps the amber hand or pointer.
- **Tests:**
  - core `tray`;
  - renderer: a fake tray's icon, click and menu pie; visibility; the Tray pie with Clock face, Always show and Move; the five faces;
  - e2e `tray`: a real `KStatusNotifierItem` app. It registers, shows with its attention dot, its menu opens as a fan from its icon with its name in the hub, Open reaches the app, and a click activates it. The app then turns Active, and its icon leaves the band.
  - e2e `traypie`: a right-click on the clock opens seven slices; Clock face, Digital; Move, Top center; both are saved.
- **Results in the lab (2026-11-30):**
  - Plasma 6.8.3: 14/14.
  - Plasma 6.6 LTS: 8/8. The image has neither Qt private headers nor KF6StatusNotifierItem, so CMake leaves out the e2e cases `show`, `statuspie`, `sliver`, `tray` and `traypie` there.
  - No Plasma installed: 4/4.

## Live status pie controls: merged (tick-tock-timepiece#5)

Rule 4.13's status pie now shows live values and works, through tick-tock-controls' `ControlHost`. It sits between the pointer and keys and the engine's `PieController`. A control opens in the pie's place and runs its own input until a selection or Back. Flip slices stay in step with their bound values.

- **The status pie** is a menu format version 2 document, built each time it opens:
  - **Volume** and **Brightness** open the dial in the pie's place, bound to `output-volume` (with Mute) and `screen-brightness`. Their slices show the value ("56%", or the switch's label when muted).
  - **Do not disturb** and **Night light** are flip slices bound to `do-not-disturb` and `night-light`. A click flips the slice and leaves the pie open (rule 2.26).
  - **Battery** opens the power profiles, marking the current one, and never power actions. Its slice shows the charge.
  - **Wi-Fi**, **Bluetooth** and **Tray apps** stay placeholders ("…").
  - A slice whose binding is missing falls back to the placeholder.
- **The bindings** (host, `statusbindings.h`; any object with tick-tock-controls' binding interface works, read by name):
  - `output-volume` and `screen-brightness`: tick-tock-controls' `OutputVolume` (PipeWire through WirePlumber) and `ScreenBrightness` (PowerDevil). They are created from `org.ticktock.controls.desktop` when it is installed; otherwise the host logs a warning and their slices are placeholders.
  - `do-not-disturb`: tick-tock-notifications' setting, over `org.ticktock.Notifications` (`DoNotDisturb`, `DoNotDisturbChanged`, `SetDoNotDisturb`) since decision 18. It is dimmed while that program is not running.
  - `night-light`: KWin's `org.kde.KWin.NightLight`. On means enabled and not inhibited. Turning it off inhibits; turning it on lifts this process's inhibition, as Plasma's Night Light applet does.
  - **Power** (`PowerStatus`): PowerDevil's power profiles (`org.kde.Solid.PowerManagement.Actions.PowerProfile`, over power-profiles-daemon), and the charge from UPower's display device.
- **Input** goes through `ControlHost`:
  - the pointer, as before;
  - the wheel turns an open control, one tick a notch;
  - on an open control, Up and Down turn it, Page Up and Page Down jump, and Enter keeps the value;
  - Esc or a right-click is Back.
- **The dial and reel** are drawn by tick-tock-controls' `ControlLayer`, above The Timepiece.
- **Long levels become the A to Z reel** (rule 2.15). The Tray pie's Move, with ten placements, now opens as a reel in the pie's place.
- **Rule 4.12:** Volume's glyph now also shows while it is muted, even when it is not set to always show.
- **D-Bus (tests):** `ActiveControl`, `StatusValues`, `PowerProfile`, `ReelMarker`; `PieShape` names the forms `reel` and `control`.
- **Build:**
  - Timepiece.qml now imports `org.ticktock.controls` at run time, as it does `org.ticktock.pieengine`.
  - The renderer and e2e tests need both modules: in the same build, or at `TICKTOCK_PIEENGINE_QML_DIR` and the new `TICKTOCK_CONTROLS_QML_DIR`.
- **Tests:**
  - renderer `statusPieControls`, with `MemoryBinding`s and a fake power object:
    - the live values;
    - flipping Do not disturb and Night light, and a flip following its binding;
    - Volume opening the dial;
    - three wheel notches taking it from 50% to 56%;
    - a right-click bringing the pie back;
    - Battery's profiles, and choosing Performance;
    - a muted Volume showing its glyph.
  - renderer `trayPie`: Move picks Top left on the reel.
  - e2e `statuspie`:
    - Do not disturb flips, stays open and is saved for tick-tock-notifications;
    - Volume opens the dial (form `control`);
    - Esc brings back the eight statuses, and Esc again closes the pie.
  - e2e `traypie`: Move opens the reel; Down turns it to Top center; Enter moves The Timepiece there.
- **Results in the lab (2026-11-30):**
  - Plasma 6.8.3: 14/14.
  - Plasma 6.6.7 LTS: 13/13. The rebuilt image has Qt's private headers and KF6StatusNotifierItem, so every e2e case runs there now.
  - No Plasma installed: 4/4.
  - tick-tock-controls' host layer does not configure on the Ubuntu image (`qt_add_resources` is unknown in `src/host/demo`), so it was built there without it. With no volume binding there, `statuspie` checks Volume as a placeholder slice.

## Status sources and the last three live values: merged (tick-tock-timepiece#6)

Every status pie slice now shows its live value (rule 4.13), and the status glyphs show when something is off or in use (rule 4.12).

- **Sources (host, `statussources.h`)**, read over D-Bus on the system bus. While a service is missing, its source is unavailable and its slice shows "…".
  - `NetworkStatus`: NetworkManager. It reads whether Wi-Fi is on, the active Wi-Fi connection's name, whether the machine is offline, and an active VPN or WireGuard connection. It re-reads on `PropertiesChanged` and when the service's owner changes.
  - `BluetoothStatus`: BlueZ, through its object manager. It reads whether an adapter is powered and the names of connected devices, and re-reads on objects added or removed and property changes.
  - `PowerStatus` gains `low`: UPower's own warning level (low, critical or action), so the threshold is the system's.
- **Live values:**
  - **Wi-Fi:** the network's name, "Not connected", or "Off".
  - **Bluetooth:** the connected device's name, "2 connected", "On", or "Off".
  - **Tray apps:** "None", "1 app" or "3 apps".
  - Choosing any of these three was only reported here; decision 31 settled it (see the decision log).
- **Glyphs (rule 4.12):**
  - Volume, while muted;
  - Network, while offline;
  - VPN, while in use;
  - Battery, while low;
  - each also when set to always show.
  - Always show in the Tray pie now lists all four.
- **D-Bus (tests):** `StatusGlyphs`.
- **Tests:**
  - host `status-sources`: both sources against stand-in NetworkManager and BlueZ services on a private bus. It covers Wi-Fi on and named, a WireGuard connection coming up, offline with Wi-Fi off, and Bluetooth powered with one device and then switched off.
  - renderer `statusSourcesShow`: the three live values, and each glyph showing and hiding.
  - e2e `statuspie`: with no NetworkManager, BlueZ or UPower in the nested session, only the always-shown glyph shows.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 15/15; Plasma 6.6.7 LTS: 14/14; no Plasma installed: 4/4.

## Dragging The Timepiece and the bead: merged (tick-tock-timepiece#7)

- **The Timepiece (rule 4.15, "moves by dragging it to any spot"):**
  - Press and hold the clock or a band without moving (600 ms), then drag.
  - The press opens its pie as before (rule 4.2); the pie closes when the move starts, and nothing is chosen.
  - The Timepiece follows the pointer, and an outline shows where it will land.
  - On release it glides to the nearest of the ten placements, which becomes the default placement. That is the same as Move in the Tray pie, and it is saved.
  - A quick stroke from the clock is still a stroke into the home pie.
  - Core: `nearestPlacement` (by the clock's spot; in a corner, the edge nearest the drop decides between its two placements) and `nearestEdge`.
- **The bead (rule 4.18, "click, hold and drag moves the bead to any edge"):**
  - Press the bead and move past the drag distance; it follows the pointer.
  - On release it settles onto the nearest edge at that point, kept whole on screen. It stays there until the default placement is free.
  - Opened there, it runs along that edge from where it sits.
  - A click without a drag still opens it, now on release rather than on press.
  - The default placement does not change.
  - Core: `OutOfWay::moveBead`.
- **While carried,** the input region covers the screen and out-of-the-way decisions wait (held).
- **Tests:**
  - core `placement` (`dropsAtTheNearestPlacement`) and `outofway` (`beadMovesToAnyEdge`);
  - renderer `dragTheTimepiece` (including a quick stroke that does not move it) and `dragTheBead`;
  - e2e `drag`, with real pointer input in the nested KWin:
    - hold the clock and drag it to the upper left: it lands at Left top, is saved, and nothing is chosen;
    - then, as a bead, drag it to the right edge: it stays a bead at that spot, and the default is unchanged.
- **Results in the lab (2026-11-30, on main with #6):** Plasma 6.8.3: 16/16; Plasma 6.6.7 LTS: 15/15; no Plasma installed: 4/4.

## The tray settings window: merged (tick-tock-timepiece#8)

- **Configure… in the Tray pie** is no longer dimmed. It opens the tray settings in an ordinary window (an xdg toplevel, not a layer surface), titled "Tray settings" (rule 4.15).
- **The window (`TraySettings.qml`)** lists every tray app: those running now, then those with settings kept from before ("not running"). Per app:
  - **Shows:** Always, When it needs attention (the default) or Never.
  - **When:** In full screen. Per screen and On a schedule were shown dimmed then; built since (decision 40).
  - PLACEHOLDER look: plain Qt Quick Controls; no plate draws this window.
- **Settings are kept by the tray app's own `Id`** (the StatusNotifierItem property), not by its `service/path`.
  - Before, Always show for a tray app was lost whenever the app restarted: KStatusNotifierItem registers under a bus name that holds its process id.
  - `TrayHost` items now carry `appId`, and `Timepiece.trayKey` picks the key.
- **Saved** in `ticktockrc`, `[Timepiece][TrayApps][<key>]` (formerly `ticktock-timepiecerc`, `[TrayApps][<key>]`): `Visibility` (left out for the default) and `FullScreen`. They are loaded at start.
- **In full screen is kept but not acted on yet:** the tray app peeking over full-screen apps (the exception to rule 4.20) is next.
- **D-Bus (tests):** `TraySettingsOpen`, `TraySettings`.
- **Tests:**
  - renderer `traySettingsKeepTheAppId`: still always shown after a restart under a new bus name, and hidden when set to Never;
  - renderer `traySettingsWindow`: Configure… asks for the window; it lists the running app and a kept one; Always makes a Passive app show; a click on In full screen keeps it; and going back to the default removes the entry;
  - e2e `traypie`: Configure… opens a real window named "Tray settings" in the nested KWin.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 16/16; Plasma 6.6.7 LTS: 15/15; no Plasma installed: 4/4.

## The time from Plasma's clock: merged (tick-tock-timepiece#10)

- The host drives the clock's time from Plasma's own clock, `org.kde.plasma.clock` `Clock`, the one the digital clock uses. It ships with plasma-workspace (Plasma 6.6 and 6.8 alike).
  - It ticks on the minute, and on the second while the detailed face shows its second hand (`trackSeconds`).
  - It follows time zone and system clock changes, such as after a resume.
- Timepiece.qml keeps its own minute-aligned timer only when standalone (tests, and the Plasma-free build), with `ownTimer`.
- **D-Bus (tests):** `ClockTime`.
- **Tests:** e2e `show` checks that the clock shows the session's time, to the minute.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 16/16; Plasma 6.6.7 LTS: 15/15; no Plasma installed: 4/4.

## The home pie from tick-tock-home, behind a feature check: merged (tick-tock-timepiece#11)

- **HomeLink (host, `homelink.h`):** asks tick-tock-home for the clock's home pie through `org.ticktock.Home` `/Home` `SummonAnchored(x, y, anchor, screen)`, the call proposed to tick-tock-home-search. tick-tock-home then opens its own home pie as the anchored, hubless fan at the clock and runs what is chosen.
  - x and y are the fan's apex in global coordinates.
  - The anchor is the edge ("bottom", "top", "left", "right"), or in a corner the corner ("bottom-left", …).
  - The screen is the screen's name.
  - These meanings are PLACEHOLDERS until the interface merges there.
- **Feature check:** the method is looked up by introspection, again whenever the service's owner changes. Only that name, with in-arguments `iiss`, counts; another signature logs a warning and counts as missing.
- **Fallback:** without it, or when a call fails (UnknownMethod and ServiceUnknown also mark it missing), the placeholder home menu opens in The Timepiece as before. The placeholder goes away once tick-tock-home's method is merged and the pins move.
- **D-Bus (tests):** `HomeExternal`.
- **Tests:**
  - host `home-link`, against stand-in `org.ticktock.Home` services: none; the expected method, called with global coordinates; a failing call; the service leaving and coming back; another signature;
  - renderer `homePieFromTickTockHome`: the clock asks instead of opening its own pie, falls back when asking fails, and opens its own pie when the method is not offered;
  - e2e `show`: with no tick-tock-home, the placeholder opens here.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 17/17; Plasma 6.6.7 LTS: 16/16; no Plasma installed: 4/4.

## Wi-Fi and Bluetooth as flip slices with lists, and the Tray apps list: merged (tick-tock-timepiece#12)

Maintainer decision 31 (see the decision log).

- **Wi-Fi and Bluetooth are flip slices** bound through tick-tock-controls' `ControlHost`:
  - `wifi`: NetworkManager's `WirelessEnabled`, unavailable without a Wi-Fi device;
  - `bluetooth`: every BlueZ adapter's `Powered`, unavailable without an adapter;
  - host `WifiBinding` and `BluetoothBinding` in `statusbindings.h`.
  - A click or a stroke flips them (rule 2.26), and their slices keep the live value.
- **Holding still on either slice for 600 ms** (the drag's hold) opens its list in the status pie's place, without flipping it.
  - **Wi-Fi:** the networks in range, one per name, the connected one first, then by strength. Hidden networks are left out. A new scan is asked for each time.
    - Choosing a network activates its saved connection.
    - A network with no saved connection is added and activated; NetworkManager asks for its password through the session's secret agent.
  - **Bluetooth:** the paired devices by name. Choosing one connects it, or disconnects it if it is connected.
  - The hold is The Timepiece's own: menu format version 2 has no "flip with a list" (interface needs).
- **Tray apps** opens a list of every tray app, hidden ones included. Choosing one activates it, as a click on its icon does (open point 43). More than eight open as the A to Z reel (rule 2.15).
- **Tests:**
  - renderer `statusFlipsAndLists`: Wi-Fi flips off and the pie stays open; holding Bluetooth opens the paired devices without flipping it, and choosing Mouse toggles it; holding Wi-Fi lists Home before Cafe, and choosing Cafe connects; Tray apps lists a hidden app, and choosing it activates it.
  - host `status-sources`, against the stand-ins:
    - Wi-Fi: networks, one per name, the connected one first, saved and secured marked; a scan is requested; a saved network is activated and a new one is added on its strongest access point; Wi-Fi is switched off.
    - Bluetooth: the paired devices, switching on, and connecting a device.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 17/17; Plasma 6.6.7 LTS: 16/16; no Plasma installed: 4/4.

## Meta and press-drag moves The Timepiece: merged (tick-tock-timepiece#13)

Maintainer decision 35, way 2.

- **Meta held with a press-drag** on the clock or a band moves The Timepiece at once, with the same follow, outline and landing as the hold. A plain press still opens the pie, and a plain stroke still chooses.
- **Meta works.** KWin's own Meta-drag window move does not take a press on a layer surface (checked in the nested KWin, Plasma 6.8.3 and 6.6.7), so Meta is the default.
  - Alt also works, as a setting: `[Timepiece] MoveModifier=alt` in `ticktockrc`, or `--move-modifier alt`.
- **How it is read:**
  - The layer surface has no keyboard until one of its pies is open, so it cannot see Meta at the moment of the press. The press opens the pie as usual, which gives the surface the keyboard and the modifiers.
  - On the first move past the drag distance with the modifier held, the move starts and the pie closes. The pie can show for that moment (PLACEHOLDER, open point 45).
- **Fake input** gains `keydown` and `keyup`, to hold a key across other input.
- **D-Bus (tests):** `MoveModifier`.
- **Tests:**
  - renderer `modifierDragMovesAtOnce`: with Meta and with Alt it moves at once, with no hold and no pie left open; the other modifier does not move it.
  - e2e `modifierdrag`, new: Meta held and drag in the nested KWin moves The Timepiece to the top right, with no pie left open and nothing chosen; the same with `--move-modifier alt` and Alt.
  - The e2e session now stops the app by its process id and waits for its D-Bus name to go (`stop_app`). On Ubuntu's `sh`, `kill $(jobs -p)` left the first app running, so the second case talked to it.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 18/18; Plasma 6.6.7 LTS: 17/17; no Plasma installed: 4/4.

## The tray peek over full-screen apps: merged (tick-tock-timepiece#14)

Maintainer decision 39, the exception to rule 4.20.

- **When it peeks:** behind a full-screen app, a tray app set to show "in full screen" (tray settings) that needs attention shows only its icon. The rest of The Timepiece stays behind.
- **Where:** at its usual spot in the band, where it would be with The Timepiece shown at its placement (`usualIconRect`), with its amber dot.
- **The surface:** a second layer surface on the **overlay layer**, above full-screen windows, the size of the screen.
  - Its input region is only the icons, and it never takes the keyboard.
  - It is mapped only while an icon peeks or fades.
  - The main surface stays unmapped.
- **A click** on the icon activates the app, as in the band.
- **When the attention ends**, the icon fades out (760 ms at the default look, PLACEHOLDER: the bead's fold back), and the surface then unmaps.
  - An app set to Never does not peek, and neither does one without the full-screen setting.
- **Renderer:** `Timepiece.peekItems` and `TrayPeek.qml`.
- **Host:** the overlay surface, its input mask, and the test-only state commit now shared by both surfaces (`commitWindowStateForTests`).
- **D-Bus (tests):** `PeekShowing`, `PeekIcons`, `PeekRect`, `PeekCandidates`. `TrayItems` now also shows each app's key (`[appId]`).
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 19/19; Plasma 6.6.7 LTS: 18/18; no Plasma installed: 4/4.
- **Found on the way:** a KStatusNotifierItem's `Id` is "<application name>_<item id>" (for example `timepiece-test-trayapp_ticktock-test-tray`), and that is the key its settings are kept under.
- **Tests:**
  - renderer `trayPeek`:
    - no peek while shown;
    - behind a full-screen window, only the app set to full screen peeks, at its usual spot;
    - a click activates it;
    - when its attention ends it goes.
  - e2e `peek`, new, with the real KStatusNotifierItem test app and a full-screen window in the nested KWin:
    - The Timepiece goes behind and its surface unmaps;
    - the overlay surface maps with only that icon, at the spot it had in the band;
    - a click activates the app, whose attention then ends, and the peek goes.

## The home pie from tick-tock-home's menu, drawn here: merged (tick-tock-timepiece#15)

Integration decision 42, with tick-tock-home-search#6 merged.

- **The clock's home pie comes from one of three places, in this order:**
  1. tick-tock-home's `Menu()`, read at each summon and drawn here as the clock's fan. A click, and a press-drag-release stroke (rule 4.2), both work. Choosing a leaf calls `Activate(path)` ("/"-separated ids, such as `power/lock`), and tick-tock-home runs it.
  2. `SummonAnchored`, when `Menu` or `Activate` is missing or `Menu()` gives nothing: tick-tock-home opens its own pie.
  3. The placeholder home menu, when neither is offered or the summon fails.
- **Fix:** `SummonAnchored`'s `anchor` is the direction the fan opens, as tick-tock-home implements it. A clock on the bottom edge sends `top`; in the bottom-left corner, `top-right`. It used to send the edge itself.
- **InvalidArgs** (an anchor or screen home does not know) counts as a failed summon, so the placeholder opens. The method stays marked as offered.
- **Each method is found by introspection with its exact signature:** `Menu` with no in-arguments, `Activate(s)`, `SummonAnchored(iiss)`.
- **D-Bus (tests):** `HomeSource` ("tick-tock-home" or "placeholder").
- **Tests:**
  - host `home-link`: Menu and Activate against a stand-in served from its own thread (Menu is a blocking call), and InvalidArgs.
  - renderer `homeMenuDrawnHere`:
    - home's menu as the fan;
    - Power, then Lock, activates `power/lock`;
    - a press-drag-release stroke to Windows activates `windows`;
    - without Menu, the fallback summon with anchor `top`.
  - renderer `homePieFromTickTockHome`: the anchor is now `top`.
  - e2e `home`, new, with the **real tick-tock-home** in the nested KWin:
    - The Timepiece draws home's eight slices (Apps, Windows, Context, Table, Power actions, Settings, Music, Favorites);
    - choosing Table closes the pie, and tick-tock-home runs `home.table`.
    - It runs when the build is given `TICKTOCK_HOME_EXECUTABLE` and `TICKTOCK_INPUT_QML_DIR`, or has those targets, as in the integration build. Otherwise it is left out.
- **Results in the lab (2026-11-30):** Plasma 6.8.3, with tick-tock-home-search and tick-tock-input main built beside it: 20/20; Plasma 6.6.7 LTS (no tick-tock-home there, so `home` is left out): 18/18; no Plasma installed: 4/4.

## Pies routed through tick-tock-input's PieInputArea: merged (tick-tock-timepiece#16)

- **While any of The Timepiece's pies is open**, tick-tock-input's `PieInputArea` takes all input over the surface, through the input matrix rows (matrix format version 2), and drives the pie or the control open in its place through `ControlHost`. This covers the home, status, Tray and list fans and the tray app pies.
  - Inputs: pointer, touch, pen, keys and the wheel.
  - It replaces The Timepiece's own placeholder catcher, wheel and key handlers.
  - Esc and a right-click are Back, the arrows step, and Enter selects. The wheel, Up and Down turn an open control, and Page Up and Page Down jump. These are the matrix's rows, as in home-search.
- **The Timepiece's own rules stay on top**, and every other press falls through to the input layer:
  - a click on the clock or the band whose pie is open closes it, and one on the other switches (open point 11);
  - a hold on Wi-Fi or Bluetooth opens its list. The hold now watches the pie (`held`, `pointer`), so it ends when the press is let go or the pointer moves away.
- **A press on the clock or a band that opens a fan** stays with it until it is released, and is forwarded the same way, so rule 4.2's one-stroke choice works as before.
- **Build:**
  - The renderer imports `org.ticktock.input` at run time.
  - The renderer and e2e tests need it, at `TICKTOCK_INPUT_QML_DIR` (or the target), and the matrix at `TICKTOCK_INPUT_MATRIX`. The matrix defaults to tick-tock-input's `data/desktop-release1.json` in the integration build, as home-search does.
  - An installed tick-tock-input puts the matrix where `PieInputArea` finds it.
- **Tests:** the existing renderer and e2e tests now drive the pies through the input layer, and all pass unchanged. They cover keys (Esc, Down and Enter on the reel), right-click Back, the wheel on the dial, strokes and clicks, and the hold on Wi-Fi and Bluetooth.
- **Results in the lab (2026-11-30)**, with tick-tock-input main: Plasma 6.8.3: 20/20; Plasma 6.6.7 LTS: 18/18; no Plasma installed: 4/4.

## The microphone glyph: merged (tick-tock-timepiece#17)

- **The microphone glyph shows while any app captures audio** (decision 32), right after Volume.
  - `MicrophoneStatus` (`src/host/microphonestatus.*`) reads PipeWire through WirePlumber (libwireplumber-0.5, as tick-tock-controls' volume binding does).
  - An app captures while one of its capture streams (media.class `Stream/Input/Audio`) is running.
  - Paused streams and level meters (`stream.monitor`, such as a VU meter's peak-detect stream) do not count.
  - It reconnects when PipeWire comes back.
- The renderer takes it as `microphone` (`available`, `inUse`, `apps`). It shows nothing without one. The glyph is a placeholder letter, M.
- **Build:** the host builds it only when libwireplumber-0.5's development files are found. CI's Plasma job now installs `pipewire` and `wireplumber`.
- **Tests:**
  - the renderer test drives a stand-in: the glyph shows while in use, sits after Volume, hides while PipeWire is gone, and is in Always show;
  - `host.microphone` runs a real PipeWire and WirePlumber of its own, with a null source as the microphone and capture streams of its own. It checks that the glyph shows while an app records and names the app, that a level meter does not count, and that it is unavailable when PipeWire stops. It skips without PipeWire.
- **Shared process:** tick-tock-controls' `OutputVolume` also initialises WirePlumber in this process, with `WP_INIT_ALL`. GLib aborts if its log writer is set twice, so this class leaves that flag out.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 21/21, including `host.microphone`; Plasma 6.6.7 LTS: 18/18 (no libwireplumber-0.5 development files there, so the glyph is left out); no Plasma installed: 4/4.

## The tray settings' Per screen and On a schedule: merged (tick-tock-timepiece#18)

Decision 40. The data model is in `src/core/tray.h`; the look is a placeholder.

- **Stored** in `ticktockrc`, `[Timepiece][TrayApps][<app key>]`, next to `Visibility` and `FullScreen`:
  - `Screens=DP-1,eDP-1`: the screens (connector names) on which the icon may show or peek. With no `Screens` key it may show on every screen; an empty list means none.
  - `Schedule=Mon,Tue,Wed,Thu,Fri 09:00-17:00; Sat 10:00-12:00`: ranges separated by `;`, each made of days and a time range.
    - Days are `Mon`…`Sun`, as a list or a span such as `Mon-Fri`.
    - `HH:MM-HH:MM` runs from the first time up to the second. A range whose end is not after its start runs past midnight and counts under the day it starts. A start equal to the end means the whole day.
    - With no `Schedule` key there is no schedule.
- **Rules** (core: `parseTraySchedule`, `formatTraySchedule`, `trayScheduleActive`, `effectiveTrayVisibility`, `trayShowsOnScreen`):
  - Inside a range, the chosen Visibility applies. Outside every range, the default (When it needs attention) does.
  - Per screen limits both the band and the peek. Always show (the Tray pie) still wins over the visibility in effect, except Never (open point 19).
- **Renderer:** `traySchedule` and `trayScreens` (maps by app key), and `screenName` (the window's screen, from `Screen.name`; open point 15).
  - The visibility in effect follows `now`, which Plasma's clock updates every minute.
  - The controller turns the stored form into a list of ranges and back for the window.
- **Window** (PLACEHOLDER look and wording, plain controls):
  - Per screen shows a check box for each connected or remembered screen. It starts with every connected screen ticked.
  - On a schedule shows a list of ranges: a check box per weekday, from and to fields (`HH:MM`), Remove, and Add a time. A new schedule starts as weekdays 09:00 to 17:00 (PLACEHOLDER).
  - A range left with no days, or with a time that is not `HH:MM`, is dropped when saved.
- **Tests:**
  - core: parsing and writing, ranges past midnight and round the week's end, the fallback, per screen;
  - renderer: the band follows the schedule and the screens, and the window's controls write both;
  - e2e `trayrules`: Schedule and Screens load from the settings file and hide the test app's icon, which shows again without them.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 22/22; Plasma 6.6.7 LTS: 19/19; no Plasma installed: 4/4.

## Artbook 5.12 and 5.13: covering, Night light's pad, the amber microphone: merged (tick-tock-timepiece#19)

The rules of artbook 5.12 and 5.13 that change behaviour (the looks follow in a second pull request):

- **Covering (rule 4.17):**
  - Only application windows on the same screen and desktop cover.
  - A dialog counts as its parent. libtaskmanager does not name a window's parent, and KWin marks dialogs skip-taskbar. So `WindowWatcher` now reads a `TaskFilterProxyModel` over the window tasks (`TasksModel` always drops skip-taskbar windows), and keeps a skip-taskbar window only when its process also has an ordinary window.
  - Other skip-taskbar windows don't count. Nor do menus, tooltips, notifications and shell surfaces, which are not windows in the model.
  - Overlaps of 8 px or less, across or along, don't count (core: `Rect::overlapsBy`, `Config::coverSlack`).
  - Following the current desktop and activity is done here, since Plasma 6.6's filter cannot follow the current desktop.
- **The bead (rule 4.18) and the sliver (rule 4.19):** already as decided. The 6 s fold-back is fixed (`--rebead-ms` is for tests only). A dropped bead stays and opens where it lands. The sliver lies on the edge The Timepiece sat on, as long as it and in its place.
- **Night light (rule 4.13):** a flip slice, and holding it opens its hub pad in the pie's place.
  - The pad is tick-tock-controls' `NightLight` pair binding (`night-light`), which the host now loads with `OutputVolume` and `ScreenBrightness`.
  - The flip's own binding is renamed `night-light-on` (class `NightLightSwitch`).
  - The pad opens as a fan of that one `hub-pad` slice, chosen at once.
- **The microphone glyph is amber while any app records (rule 4.12):** an amber disc under a dark glyph (plate p. 103). The attention dot's amber is #FFB23F (final, kept in the QML until tick-tock-themes exposes it).
- **Wording:** the live values and the list wording are final (rule 4.13, plate p. 95), and choosing a tray app in the Tray apps list activates it.
- **Tests:**
  - core: 8 px overlap;
  - renderer: Night light's hold opens the pad and its click still flips; the amber flag;
  - e2e `covering` (new): a test window's dialog over the spot makes it dodge; an 8 px overlap does not, 20 px does;
  - e2e `statuspie`: the hold opens `hub-pad` in the real app when the controls desktop module has `NightLight`.
- **Results in the lab (2026-11-30)**, with tick-tock-controls main: Plasma 6.8.3: 23/23; Plasma 6.6.7 LTS: 21/21 (no `NightLight` there, so the e2e pad check is skipped); no Plasma installed: 4/4.

## tick-tock-input's fake-input driver: merged (tick-tock-timepiece#20)

- **The e2e tests now drive KWin through tick-tock-input's `ticktock-fake-input`**, and the copy here (`tests/e2e/fakeinput.c`) is gone. Its `keydown` and `keyup` arrived in tick-tock-input#7.
- **How the build finds it:**
  1. the `ticktock-fake-input` target, in the integration build;
  2. `TICKTOCK_FAKE_INPUT_EXECUTABLE`;
  3. the one beside `TICKTOCK_INPUT_QML_DIR`, that is, tick-tock-input's build `bin`, built with `BUILD_TESTING` and `TICKTOCK_PIEENGINE_QML_DIR`.
  Without any of them, the e2e tests are left out.
- **Results in the lab (2026-11-30)**, with tick-tock-input main: Plasma 6.8.3: 22/22; Plasma 6.6.7 LTS: 20/20; no Plasma installed: 4/4.
- **The microphone glyph on Plasma 6.6 LTS** is confirmed in the lab (2026-11-30): the rebuilt image (tick-tock-shell#17) has libwireplumber-0.5 0.5.13, and `host.microphone` runs all its cases.

## Artbook 5.13 looks: moving, tray settings, the peek: merged (tick-tock-timepiece#21)

The plates' values are final (artbook 5.13). They stay in this project's QML until tick-tock-themes exposes them.

- **Moving The Timepiece (rule 4.15, plate p. 92):**
  - The clock's ring fills in amber during the 600 ms hold (`holdRing`, `holdProgress`).
  - While it is carried, the ten placements show as faint dashed outlines (400 × 80 px, 80 × 400 on a side edge), at each placement's end of its edge. The nearest is lit amber (`dropTarget`). They stay inside the screen, 8 px from its edges (PLACEHOLDER inset; the plate gives no value).
  - Let go, it glides into the lit placement in 280 ms (`glideMs`, `gliding`).
- **Tray settings (rule 4.15, plate p. 98):**
  - Columns App, Shows, When and In full screen (a switch). Each app has its icon on a tile, its name, and "(not running)" beside a closed one.
  - When is one choice (Always, Per screen, On a schedule), and the row opens its screens or its time ranges in place. Choosing one clears the other's key.
  - Time ranges appear as "09:00 – 17:00" pills with editable ends, and weekday dots that are amber when chosen. A range left with no days goes. "+ Add a time range".
  - Screens appear as chips, "Screen 1 · <model>", amber when chosen.
  - The window is 1040 × 640, with Ember's dark panel. The combo boxes and switch are still the system style.
- **The peek (rule 4.20, plate p. 103):**
  - The icon sits on a glass disc of radius 24 px (fill rgba(14,17,24,0.9), rim rgba(255,255,255,0.22)), with the attention dot (radius 6 px, #FFB23F) on its rim.
  - It fades in over 280 ms and fades out once attended.
  - The disc is the surface's input region. `PeekRect` still reports the icon's usual spot (`spots`).
- **Tests:**
  - renderer: the ring during the hold; the outlines' sizes and the lit one; the 280 ms glide; the disc's size and centre; the dot; the When choice; weekday dots and screen chips.
  - The settings tests look rows up afresh after each change, since the list is rebuilt.
  - With `TICKTOCK_TIMEPIECE_SNAPSHOT` the renderer test also saves the carry, the tray settings and the peek.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 23/23; Plasma 6.6.7 LTS: 21/21; no Plasma installed: 4/4.

## The tray app pie through tick-tock-context-pies' translator: merged (tick-tock-timepiece#22)

- **When `TickTock::ContextPiesHost` is in the build**, a tray app's pie (rule 4.14) is read and translated by tick-tock-context-pies (its `menureaders.h`, `fetchDBusMenu`, `dbusMenuSource`, and its core's `translate`). The integration build has the target.
  - Slices get stable ids from their labels (`action:open`).
  - The fan puts the default first and destructive items at the far end, pulled past the rim (rules 2.29, 2.37: `Shape::Fan`).
  - Slot memory keeps positions per app across restarts (rule 2.30). It is keyed by the item's own Id with target kind "tray", in tick-tock-context-pies' file (`$XDG_STATE_HOME/tick-tock/context-pie-slots`, PLACEHOLDER location). It shares the key with its `ShowTrayMenu`.
  - Both programs write that file, so each opening reads, updates and saves it through tick-tock-context-pies' locked `updateSlotMemory` (tick-tock-context-pies#7: a lock file, then an atomic save). If the lock is not had within 2 s, the pie opens without memory.
  - The hub keeps the app's title and status line.
  - Every leaf stays `tray.menu` (the item, and the DBusMenu id as `ref`), so choosing still goes through `TrayHost::menuEvent`.
- **Without the target**, the tray pie keeps this project's own DBusMenu reader (`src/host/dbusmenu.*`).
- **Builds of this project alone** can add a tick-tock-context-pies checkout with `TICKTOCK_CONTEXTPIES_SOURCE_DIR`; its core and readers are built from it, without its tests or renderer.
- `TrayMenuReader` (D-Bus, for tests) says which reader is in use. The e2e tests now set `XDG_STATE_HOME` to their own folder.
- **Tests:** e2e `tray` with context-pies: the app's fan (Open, Mute, Quit), choosing Open reaches the app, and the slot memory holds `[<item Id>|tray|]` with `action:open`, `action:mute` and `action:quit`.
- **Results in the lab (2026-11-30)**, with tick-tock-context-pies main (7ce9d0c):
  - Plasma 6.8.3 with context-pies' readers: 23/23;
  - Plasma 6.8.3 without them: 23/23;
  - Plasma 6.6.7 LTS: 21/21;
  - no Plasma installed: 4/4.

## The overview button, through tick-tock-windows: merged (tick-tock-timepiece#23 and #27)

- **The overview button (rule 4.7) opens tick-tock-windows' window overview**: `org.ticktock.Windows /Windows ShowOverview("timepiece")` (tick-tock-windows#3; rule 5.15, every way in opens the same overview).
- **Lit while the overview is open:** an amber ring, like the recall button's, from `OverviewOpen`. `WindowsLink` reads it once when the service appears, then follows `PropertiesChanged` (tick-tock-windows#4; the 400 ms poll it replaced is gone).
- **Feature-checked like HomeLink:** `ShowOverview(s)` and `OverviewOpen` (b) are found by introspection with exact types, again whenever the service's owner changes. Without them the button is dimmed (opacity 0.4, PLACEHOLDER); a click on it then asks for nothing and emits `overviewUnavailable()`.
- The introspection helper is shared with HomeLink (`src/host/dbusintrospection.h`).
- `OverviewRect`, `OverviewAvailable` and `OverviewLit` on D-Bus, for tests.
- **Tests:**
  - host `windows-link`, with stand-in services: with no service; with the interface as merged (the overview is asked with "timepiece", lit and unlit through `PropertiesChanged`, the service going away and coming back); with another ShowOverview signature;
  - renderer: the button is dimmed without it, a click asks with "timepiece" and opens no pie, and it is lit while the overview is open.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 24/24; Plasma 6.6.7 LTS: 22/22; no Plasma installed: 4/4.

## Renderer tests on Qt 6.8 (Debian 13): merged (tick-tock-timepiece#24)

- **The tray settings tests wait for the window's polish before each click** (`QQuickTest::qWaitForPolish`). A row rebuilt after a settings change is laid out on the next polish. On Qt 6.8.2 (the shell's Debian 13 job) the click on Saturday's dot landed where the dot was first put, and missed it. The renderer test links Qt6::QuickTest for this.
- **Two warnings are gone:** `Connections { target: root.home }` and ControlHost's `bindings` now take `null` and `[]` when the host or a test leaves them undefined.
- **Not reproduced on Debian in the lab:** building a Debian image ran the shared guest out of disk. Lab: Plasma 6.8.3 and Plasma 6.6.7 LTS renderer tests pass, with no warnings.

## The tray schedule on Qt 6.8 (Debian 13): merged (tick-tock-timepiece#26)

- **The cause of the Debian 13 failure (Qt 6.8.2):** the tray settings window edited the schedule's ranges as the controller returned them. On Qt 6.8 that QVariantList comes as a sequence whose elements are copies, so the change to `ranges[i]` was lost: a click on a weekday dot did nothing.
  - Users on Qt 6.8 were affected as well, not only the test.
  - Qt 6.12 hands back a plain array, which is why Arch passed.
- **The fix:** `rangesOf` copies the ranges into plain JavaScript objects before they are edited.
- tick-tock-timepiece#24's wait for polish was not the cause; it stays, as it is harmless.
- **Results (2026-11-30):**
  - Debian 13 (Qt 6.8.2), in a debian:trixie container on the Dell: renderer test 25/25, no warnings;
  - in the lab, Plasma 6.8.3 and Plasma 6.6.7 LTS: the renderer test and the tray-settings tests pass.

## The core as a pill of its own: merged (tick-tock-timepiece#28)

- **The maintainer's finding on the Dell (Plasma 6.7.5): "The core of the timepiece doesn't look right. It should be a second pill."** The Timepiece drew one unbroken light pill, with the recall and overview buttons as letters on it.
- **Now, as rules 4.6 and 4.7 and plates pp. 92 and 103 draw it:**
  - Two outer bands: dark (Ember), 24 px thick, as long as what they hold. Each has a tapered outer end, a hairline rim, and the clock's ticks along the edge that faces the screen's edge. They run on under the core to the clock, so the pills are unbroken behind the face.
  - The core pill: raised, lighter and thicker (30 px), with round ends (see the next section; the plates drew pointed ones). It holds the recall and overview buttons, with the clock in its middle when centered and at its end when aligned.
  - Side edges: the same shapes turned a quarter, with the ticks on the screen-edge side.
  - The clock face is Ember's too: a dark face, light ticks and hands.
  - The recall and overview rings sit inside the core pill.
- **Tests:** renderer `corePillAndBands`: the core spans recall, clock and overview, with the clock in its middle; it is thicker than the band and on the same line; the band ends at the clock, under the core. With `TICKTOCK_TIMEPIECE_SNAPSHOT` the renderer test also saves the placement at left-top.
- **What the plates leave out** is in open point 13.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 24/24; Plasma 6.6.7 LTS: 22/22; no Plasma installed: 4/4.

## The active theme from tick-tock-themes: merged (tick-tock-timepiece#29)

- **The pies are drawn by the active theme's look** (`PieView { look: ActiveTheme.look }`, tick-tock-themes#7). Ember's look, not the desktop's blue highlight, which the maintainer saw.
- **The colours come from `ThemePalette`** (`id: themePalette`; not `palette`, which every Item has as a property of its own):
  - the bands are the theme's surface (`window`), the core pill its fill (`button`), and rims and ticks its text, faint;
  - the clock face is the theme's hub colour (`base`), its ticks `mid`, and its hover rim `highlight`;
  - the tray settings window takes the same roles. Its own `palette.*` assignments for the controls stay.
- **Build:** `org.ticktock.themes` is a dependency of the QML module. The renderer and e2e tests need it, at `TICKTOCK_THEMES_QML_DIR` or the `TickTockThemesQml` target.
- **Lab note:** tick-tock-themes main does not configure without Qt Multimedia (reported; built here with `-DTICKTOCK_THEMES_SOUND=OFF`).
- **Results in the lab (2026-11-30)**, with tick-tock-themes main (d5683d0): Plasma 6.8.3: 24/24; Plasma 6.6.7 LTS: 22/22; no Plasma installed: 4/4. The snapshots show the pills as before and the status pie in Ember's look.

## Icons on the status pie's slices: merged (tick-tock-timepiece#30)

- **Every status slice now has an icon (rule 1.13: icon first).** The status pie's 22.5° slices have no room for a label: tick-tock-themes#11 fits labels to their sectors and would cut them to "Vo…". The label stays, as the slice's name and the aimed text.
- **The icons are PLACEHOLDER Breeze names**, since the plates draw no glyphs for the status pie. Some follow the state:
  - Wi-Fi: `network-wireless`, or `-disconnected` when off;
  - Bluetooth: `network-bluetooth`, or `-inactive` when off;
  - Brightness: `brightness-high`;
  - Volume: `audio-volume-high`, or `audio-volume-muted` when muted;
  - Do not disturb: `notifications-disabled` when on, `notifications` when off;
  - Night light: `redshift-status-on`, or `-off`;
  - Battery: `battery-full`, or `battery-full-charging`;
  - Tray apps: `view-more-symbolic`.
- **Tests:** the renderer test checks that every slice has an icon. Lab: renderer and e2e `statuspie` pass on Plasma 6.8.3 and 6.6.7 LTS.

## The core pill: round ends and the plates' colour: merged (tick-tock-timepiece#31)

- **The maintainer on the Dell (2026-11-30): "The core pill is there but its not the right color and it's using pointed edges, not round."**
  - The maintainer decided: the core pill has round ends, a true pill. Built; this overrides the plates' pointed ends.
  - The bands keep the plates' tapered outer ends (maintainer, 2026-11-30: only the core is a pill).
- **The core's colour is the plates' #1d232e** (pp. 92 and 103, sampled), a raised bluish grey over the bands.
  - Ember has no token for it. `ThemePalette.button` (Ember's `fill`, #ffffff0b over the surface) comes to about #181b22, darker and greyer; `light` and `midlight` are greyer still.
  - So the core takes the plates' value directly (`coreColor`, PLACEHOLDER) until tick-tock-themes has a token for a raised pill (interface needs).
- **The clock face is the plates' surface colour too:** `themePalette.window` (Ember's `surface`, #0e1118, as the plates draw it), not `base` (Ember's `hub`, #151a23).
- The bands stay `window` (#0e1118), which matches the plates.
- **Results in the lab (2026-11-30):** Plasma 6.8.3: 24/24; Plasma 6.6.7 LTS: 22/22; no Plasma installed: 4/4. Colours sampled from the snapshot: core #1d232e, bands #0e1118, face #0e1118.

## Zoom on The Timepiece, and fans that move when cut off: merged (tick-tock-timepiece#32)

- **Zoom (rule 1.15; maintainer decisions above):**
  - `zoom` (0.5 to 3.0, the engine's limits) scales every size: the clock, the bands, the core pill, the core buttons, the icons and glyphs, the ticks and the face's lines. The order along the edge and the centering stay.
  - One notch is ×1.12, the engine's `zoomStep`.
- **Each element's own zoom** (maintainer decision, updated 2026-12-01):
  - **The clock's zoom is the person's setting.** It is saved when they zoom and followed live when it changes elsewhere, such as a settings page. Since the clock key (below) it lives in the pie engine's `RememberedZoom`, key `timepiece/clock`. It is shown within the limits and never written back clamped, so it is never reset silently.
  - **Each of the clock's fans keeps its own zoom**, through the pie engine's `RememberedZoom` (tick-tock-pie-engine#10): the summon passes the fan's key, and the engine opens the fan at its remembered zoom and keeps what its own zoom input sets. Keys: `timepiece/home`, `timepiece/tray`, `timepiece/app`, and `timepiece/status` for the status pie with its lists and Night light's pad. The clock's zoom does not carry over to the fans.
  - When tick-tock-home draws the home fan itself, The Timepiece calls `SummonAnchoredKeyed(iisss)` with `timepiece/home` (tick-tock-home-search#16) when home offers it (found by introspection), and falls back to `SummonAnchored(iiss)`, under home's own key, otherwise. Host test `home-link` covers it.
- **The bare clock:** tick-tock-input's matrix format 5 rows (`when: timepiece`), through a `PieInputArea` over the clock with `onTimepiece` true, which gives `timepieceZoomRequested(delta)`. Covered: Ctrl and the wheel, a pinch, Ctrl with plus, = or minus. It sits under the clock's MouseArea, so clicks stay the clock's. The keys need the keyboard: see the next section.
- **A zoom applies at once**, not as a slide.
- **Fans that would be cut off** (maintainer decision, adding to rule 4.2):
  - `fittingFan` (core) tries, in order: the usual fan at its apex; the usual fan shifted along the edge past the clock, just far enough; for a quarter fan the other quarter, and for a half fan a quarter toward the side with more room, each where it is and then shifted. The first that lies whole on screen is taken; if none does, the usual one.
  - The fan's radius is the engine's `metrics.radius` (150 px at zoom 1), read from `PieController.metrics` (tick-tock-pie-engine#16).
- **The core pill's colour** is now the theme's: `ThemePalette.raised` (tick-tock-themes#14; Ember's is the plates' #1d232e).
- **Tests:**
  - core `fansShiftOrFlipWhenCutOff`;
  - renderer `zoomScalesOnlySize` (zoom 2 doubles every size, same order, limits);
  - renderer `eachElementHasItsOwnZoom` (Ctrl and the wheel on the bare clock zoom it and count as the setting; a setting read back is not saved again; the home fan opens at its own zoom, zooming it leaves the clock alone, and it reopens at its own);
  - renderer `fanFitsAtEveryZoom` (an 800 px wide screen, the home fan at zoom 3: it opens as a quarter fan, shifted, whole on screen);
  - e2e `zoom` (Ctrl and = through the input layer, saved; the clock twice as big at zoom 2 with the fan at its own zoom; a fan at zoom 3 from the top right).
- **Results (2026-12-01):**
  - lab: Plasma 6.8.3 25/25, Plasma 6.6.7 LTS 23/23, no Plasma installed 4/4;
  - the Dell (Plasma 6.7.5), in a nested headless KWin at 1920 × 1080 with tick-tock-input main: the clock is 44, 66 and 132 px at zooms 1, 1.5 and 3, the home fan opens at its own zoom (rim 150, then 450 at its own zoom 3), and the fan lies whole on screen.
  - The Dell's installed tick-tock-themes predates `raised` (tick-tock-themes#14), so the core pill draws black there until the pin moves.

## The keyboard comes back to the app: a key surface of its own

- **Found while building the clock's keyboard:** after one of The Timepiece's pies closed, typing did not come back to the active app. The same held after the clock gave its keyboard back.
  - KWin activates a top-layer surface when it asks for the keyboard, and does nothing when it sets `keyboard_interactivity` back to none while staying mapped. So the keyboard stayed on The Timepiece's surface: no `wl_keyboard.leave` (seen in a `WAYLAND_DEBUG` trace).
  - Home, the notification recall and context pies unmap their surface instead, and KWin hands the keyboard on then.
- **Now:** The Timepiece's own surface never takes the keyboard. A 1 × 1 transparent layer surface of its own, `KeyCatcher` (`src/host/main.cpp`), is mapped with exclusive keyboard only while a pie is open or the pointer is over the clock. It is unmapped as soon as neither holds, and that unmapping gives the keyboard back.
  - It takes no pointer input (its input region is off the surface).
  - It sends every key to the open pie's `PieInputArea`, or the clock's.
  - The wheel's Ctrl comes with the connection's keyboard state, so Ctrl and the wheel over the clock work too.
  - The main surface's focus-loss check moved to the key surface; leaving the main surface also gives the clock's keyboard back.
- **The upstream fix** is drafted in `patches/kwin/` (bug report and merge request text, `0001-layershell-give-the-keyboard-back.patch`, `build-and-test.sh`): hand activation on when a layer surface gives up the keyboard. The maintainer files it (decision 47, 2026-12-01). The key surface stays until it lands in every supported Plasma release. The Timepiece does not depend on it.
  - **Built and tested (2026-12-01, the Dell, in podman, two build jobs):**
    - The patch applies to KWin master 63ea98b. The `Plasma/6.8` backport is built on 0fc3780.
    - KWin's `kwin-testLayerShellV1Window` passes whole, with the render node passed in (`--device /dev/dri/renderD128`). That includes the patch's new `testDeactivateGivesFocusBack`: a layer surface that drops the keyboard hands activation back to the app.
    - Without a render node, `testScreenEdge` crashes in `EffectsHandler::activeFullScreenEffect()` (no effects without compositing). That crash comes from the environment, not the patch, and the script's usage line now passes the device.
- **Seen in the nested KWin only:** a modifier from the fake-input driver re-creates the seat's pointer, and a leave right after it can be lost. The e2e test pauses a second before leaving. To check with real devices on the Dell. The 5 s idle hold that covered it is off by default (`clockKeyboardIdleMs`: 0), as the integration session asked.
- **Tests (e2e `zoom`):**
  - a test app has the keyboard, and typing comes back to it after a pie opens and closes;
  - nothing holds the keyboard at rest, and the clock holds it with the pointer over it;
  - Ctrl and = zoom the clock and save it;
  - leaving gives the keyboard back, and typing reaches the app again.
  - The fake-input driver's scroll is continuous, which `PieInputArea` counts as a touchpad's (a touchpad zooms with a pinch), so Ctrl and the wheel are the renderer test's.

## The fans' remembered zoom from the pie engine: merged (tick-tock-timepiece#33)

- The session seam is gone (`fanZooms`, `applyZoomToFan`). Each fan opens through `summonFanJson`'s last argument, its zoom key, and `RememberedZoom` in `~/.config/ticktockrc` `[Pie][Zoom]` keeps it per device.
- The fit check reads the fan's own zoom from `RememberedZoom.zoomFor(key)`.
- The renderer test keeps its remembered zooms in its own config folder (`XDG_CONFIG_HOME`), and resets the fans' keys first.
- **Results in the lab (2026-12-01)**, with tick-tock-pie-engine main (56d7c1e): Plasma 6.8.3 25/25; Plasma 6.6.7 LTS 23/23; no Plasma installed 4/4.

## The clock's zoom under its own key: merged (tick-tock-timepiece#34)

Integration decision (2026-12-01): the clock's zoom moves to the pie engine's `RememberedZoom`, so the settings page finds every element's zoom in one place.

- **Where:** `~/.config/ticktockrc`, `[Pie][Zoom]`, key `timepiece/clock`, beside its fans' keys (`timepiece/home`, `/status`, `/tray`, `/app`).
- **Renderer:** `zoom` starts at `RememberedZoom.zoomFor("timepiece/clock")` and follows its `zoomChanged(key)`. `zoomBy()` (Ctrl and the wheel, a pinch, Ctrl with plus or minus) writes it with `setZoomFor`. Setting `zoom` directly shows a zoom without saving it (the host's `SetZoom` test hook). `resetFanZooms()` became `resetZooms()` and covers the clock's key too (tests).
- **Host:** the old save path is gone (`saveZoom`, `readZoom`, the `KConfigWatcher` on `ticktock-timepiecerc`, the startup read).
- **One-time copy, never losing the value** (an accessibility setting): `migrateClockZoom()` runs before the QML loads. When `[Timepiece] Zoom` is in `ticktock-timepiecerc`, it copies the value as saved (not clamped) to `timepiece/clock`, unless that key already holds one, which wins. It reads the new key back from disk, and only then deletes the old entry. If the write fails, the old entry stays and a warning is logged; the next start tries again.
- **Downgrade:** an older Timepiece started after the move finds no `[Timepiece] Zoom` and shows zoom 1. The value is still in `ticktockrc`.
- **Tests:**
  - renderer `eachElementHasItsOwnZoom`: a zoom from the clock is saved under `timepiece/clock`; a change written there from elsewhere is followed and not saved again; a zoom only shown is not saved;
  - e2e `zoom`: an old `[Timepiece] Zoom=1.5` is shown at start, is in `ticktockrc` as `timepiece/clock=1.5`, and is gone from `ticktock-timepiecerc`; Ctrl and = saves under `timepiece/clock`.
- **Results in the lab (2026-12-01):** Plasma 6.8.3 25/25; Plasma 6.6.7 LTS 23/23; no Plasma installed 4/4.

## Tray apps that send only pixmaps (former open point 17): merged (tick-tock-timepiece#39)

Rule 4.12 shows each tray app by its icon. Apps that send their icon only as pixmaps (`IconPixmap`, no icon name; common with Electron and older toolkits) used to show their title's first letter.

- **Host:** `TrayHost` reads `IconPixmap` and `AttentionIconPixmap`. Each is a list of ARGB32 images in network byte order; the largest is kept, bounded at 1024 × 1024 and checked against its byte count.
- **Order:** the icon theme's icon by name first, then the app's pixmap, then the name as it is. While the app asks for attention, its attention icon or attention pixmap comes first.
- **Served:** the item's `icon` becomes `tray-pixmap/<n>`, with a new `n` on each change so QML reads it again. `image://icon/` serves it scaled to the size asked for. Bands, the tray settings window and the peek show it without change.
- **Tests:**
  - e2e `tray`: a second test app sends only a red pixmap (`timepiece-test-trayapp --pixmap`), and it shows in a band with that pixmap;
  - the new test hook `TrayIcon(id)` reports the pixmap's size and centre colour.
- **Apps that ship their own icons:** an `IconName` that is an absolute file is read from that file. A name found under the app's `IconThemePath` (laid out as an icon theme) is read from there, .svg first, then the largest .png or .xpm. Both come after the icon theme and before the pixmap. The name may not hold a path. The walk through the folder and the file size are bounded.
- **More tests:** e2e `tray` adds an app with its own `IconThemePath` (a bare StatusNotifierItem served by `timepiece-test-trayapp --theme-path`). It ships a 16 px green and a 48 px blue icon, and shows the blue one.

## A tray app's menu read without blocking (former open point 23): merged (tick-tock-timepiece#36)

A right-click on a tray app's icon used to read its menu synchronously (AboutToShow, then GetLayout, up to 0.5 s each), with the surface frozen until a slow app answered.

- **Host:** `fetchDBusMenuLayoutAsync` (`dbusmenu.h`) makes the same two calls without blocking. `TrayHost::requestMenu(id)` uses it and emits `menuReady(id, json)`, with "" for no menu or no answer. Both the built-in reader and tick-tock-context-pies' translator build the document from the fetched layout (`menuDocument`). `menuJson(id)` stays as the blocking form.
- **Renderer:** when the tray offers `requestMenu`, `openFan("app:<id>")` asks for the menu and opens the pie when it arrives:
  - held if the icon is still pressed, so press, drag and release still chooses;
  - open as after a click if it was released;
  - not at all if there is no menu, or if another pie opened, The Timepiece was dragged, or it folded meanwhile.
- **Tests:**
  - renderer `trayAppIconAndPie`: the fake tray answers on the next event-loop pass;
  - renderer `trayMenuArrivesLater` covers a late menu after the release, a held one, no menu, and a pie opened meanwhile;
  - e2e `tray`: a real app's menu.

## The status pie's values change while it is open (former open point 24): merged (tick-tock-timepiece#42)

- A slice's description ("56%", the network's name, the charge) used to be read when the pie opened. Now, while the status pie is open, `liveStatusDescriptions` computes each slice's description with the same code that builds the menu (`statusSliceBase`). On every change, it sends the descriptions to the engine with `pie.setDescription([id], text)` (tick-tock-pie-engine#18).
- With an engine from before #18, nothing changes: the values are read when the pie opens, as before.
- Test: renderer `statusPieControls`. With the pie open, the volume goes to 0.56 and the battery to 64 %, and their slices show "56%" and "64%".

## Which screen The Timepiece is on, for notifications (decision 19): merged (tick-tock-timepiece#49)

- **Decision 19** (maintainer, 2026-12-01): notifications follow The Timepiece's screen.
- `org.ticktock.Timepiece` has a new property, `Screen` (s): the output's name as `QScreen::name()` gives it (the Wayland output name, for example `DP-1`; `Virtual-0` in a nested KWin), or "" while unknown. A `ScreenChanged(s)` signal follows a move to another output. The rectangles stay in that screen's coordinates.
- Agreed with tick-tock-notifications, which reads it in its 500 ms poll and puts its surface on that output. It stays on the primary screen when the name is empty or unknown to it.
- The Timepiece itself is still always on the primary screen (open point 15), so `Screen` names the primary output for now.
- Test: e2e `show` checks that `Screen` names an output and that the signal is exported.

## The recall count without blocking: merged (tick-tock-timepiece#43)

- **Before:** the recall button's count and its clicks went through `QDBusInterface`, whose constructor introspects the service with a blocking call. The count was then read with a blocking `Get` (D-Bus's 25 s default). A slow or hung tick-tock-notifications could freeze The Timepiece, at start too.
- **Now:**
  - `Waiting` is read with an async `Get` (2 s). A reply older than a `WaitingChanged` signal is dropped.
  - `ToggleRecall` and `OpenHistory` are sent with async calls, and a failure is logged.
- **Test:** the new e2e `recall` case uses a stand-in for org.ticktock.Notifications (`timepiece-test-window Notifications --notifications 3`). It checks:
  - the count at start (3);
  - that it follows `WaitingChanged` (5);
  - that a click on the recall button reaches the service (`ToggleRecall`);
  - that the count is 0 once the service goes.

## NetworkManager and BlueZ read without blocking: merged (tick-tock-timepiece#44)

- **Before:** the status sources read NetworkManager with a chain of blocking calls on every property change: its properties, each device until the Wi-Fi one, and each active connection, 500 ms each. BlueZ was read with one blocking `GetManagedObjects`. A slow or hung service froze The Timepiece for that long, at start too.
- **Now:**
  - NetworkManager is read on a thread-pool worker (Qt Core's `QThreadPool`, no new dependency). The snapshot is applied on the GUI thread, which also subscribes to the paths it found.
  - BlueZ's `GetManagedObjects` is an async call.
  - Both keep one read in flight, and read once more if something changed meanwhile.
- **Still blocking:** the network list and `connectTo`'s lookups, both on a user's action. Moved off the GUI thread in the next section.
- **Tests:** host `status-sources` (stand-in NetworkManager and BlueZ on a private bus) waits for the first values, as it already did.

## The tray's start without blocking on kded's watcher: merged (tick-tock-timepiece#45)

- With someone else's StatusNotifierWatcher (kded in a Plasma session), `TrayHost` read the items already registered with a blocking `Get` (1 s) in its constructor, which held up The Timepiece's start. It is now async. An item that registers meanwhile arrives by the watcher's signal, and `addItem()` ignores one it already has.
- Test: new host `tray-host` (a stand-in watcher on a private bus). The items are not there when the constructor returns and arrive after it; a later item arrives once; the host registers itself.

## The Wi-Fi list while NetworkManager is slow (former open point 46): merged (tick-tock-timepiece#48)

- **Before:** a hold on Wi-Fi read the network list with blocking calls (saved connections, then each access point, 500 ms each), and choosing a network looked up its saved connection and access point the same way. A slow NetworkManager froze The Timepiece meanwhile.
- **Host:** `NetworkStatus::scan()` reads the list on a thread-pool worker, like the status read. `networks` is now a property, empty while `scanning` is true, so an older list is never shown (decision 46). `connectTo` does its lookups on a worker too, then sends the call without blocking.
- **Renderer:**
  - the press on Wi-Fi starts the scan, so the list is often in by the time the hold (600 ms) opens it;
  - if it isn't, the list opens with one busy item, "Searching…": the pie engine draws a spinner in place of its icon, dimmed and never chosen (tick-tock-pie-engine#32; the wording is PLACEHOLDER);
  - it fills in when the networks arrive, if it is still open.
- **"The scan"** is NetworkManager's current list of access points. A fresh radio scan is requested at the same time (`RequestScan`), as before, and serves the next hold. Waiting for that one would take seconds each time.
- **Tests:**
  - host `status-sources`: the list is empty while scanning, fills in, and a new scan empties it again;
  - renderer `statusFlipsAndLists`: "Searching…" until the fake answers, then the networks; a scan answered before the hold opens the list full.

## Settings in ticktockrc, through KConfigXT (decision 18): merged (tick-tock-timepiece#50)

- **Decision 18** (maintainer, 2026-12-01): settings are hybrid. Every repository has KConfigXT-generated classes, all writing their own group in one `~/.config/ticktockrc`. The conventions and the list of groups are tick-tock-themes' `docs/settings-conventions.md` (tick-tock-themes#24).
- **`[Timepiece]`:** `timepiecesettings.kcfg` generates `TimepieceSettings` (on `KCoreConfigSkeleton`, so the host still needs only KF6 ConfigCore). It holds:
  - `Placement` (default `bottom-center`);
  - `Face` (default `classic`);
  - `AlwaysShow` (default `volume`, PLACEHOLDER, open point 12);
  - `MoveModifier` (default `meta`).
  Defaults are not written to the file.
- **Installed:** `timepiecesettings.kcfg` goes to `${KDE_INSTALL_KCFGDIR}` (`share/config.kcfg`), so Tick-Tock's System Settings modules read the `[Timepiece]` schema at run time and write through it (tick-tock-themes' settings conventions and settings map, plan task 6.3).
- **`[Timepiece][TrayApps][<app key>]`:** the per-app tray settings (`Visibility`, `FullScreen`, `Screens`, `Schedule`). They are keyed by app, so they are read and written through the class's config, not as KConfigXT entries.
- **The zoom keys** are the pie engine's `[Pie][Zoom]` (`timepiece/clock`, `/home`, `/status`, `/tray`, `/app`). The clock's moved there in tick-tock-timepiece#34; `migrateClockZoom()` still runs first.
- **Moving the older file:** `migrateSettings()` runs once at start, after the zoom.
  - It copies `ticktock-timepiecerc` into `[Timepiece]`, and its `[TrayApps][<app>]` into `[Timepiece][TrayApps][<app>]`, while `[Timepiece]` is still empty. A `[Timepiece]` already there wins.
  - It reads the copy back from disk, then renames the older file to `ticktock-timepiecerc.migrated`. It is never deleted.
  - If the copy fails, or the clock's zoom is still in the older file, it keeps the older file and tries again at the next start.
- **Do not disturb** no longer writes tick-tock-notifications' setting: it goes over `org.ticktock.Notifications` (see "Do not disturb over D-Bus").
- **Tests:** e2e `zoom` starts with an older file holding a zoom, `MoveModifier=alt` and a tray app's `Visibility=never`, and checks that:
  - all three reach `ticktockrc`;
  - the older file is now `ticktock-timepiecerc.migrated`.
  The `traypie`, `peek`, `trayrules`, `modifierdrag` and `drag` cases seed and check `ticktockrc`.

## Do not disturb over D-Bus (former open point 28): merged (tick-tock-timepiece#51)

- **Before:** the status pie's Do not disturb flip read and wrote tick-tock-notifications' own setting in its file.
- **Now:** under decision 18 a component writes only its own group of `ticktockrc`, and notifications keeps the setting in `[Notifications]`. So the flip goes through notifications' D-Bus interface (notifications#13; names agreed with that session):
  - it reads `DoNotDisturb` without blocking;
  - it follows `DoNotDisturbChanged(b)`;
  - it switches with `SetDoNotDisturb(b)`.
- **While tick-tock-notifications is not running**, the slice is dimmed. It comes back when the service appears.
- **Tests:** e2e `statuspie`, with a stand-in for the service (`timepiece-test-window --notifications`, which now has Do not disturb). It checks that:
  - a click flips it on and the service has it;
  - no settings file is written here;
  - a switch made elsewhere shows in the flip.

## The controls' animation speed (tick-tock-controls#24): merged (tick-tock-timepiece#53)

- tick-tock-controls' `AnimationSpeed` (in `org.ticktock.controls.desktop`) reads `[Controls] ControlsSpeed` in `ticktockrc`, or `[Animation] AllEffects` when it is absent, and follows it live. Off is 0, standard 1 (today's look), slower 2.
- The host binds it to the renderer's new `controlsMotionScale`. The `ControlLayer` in the pie's place runs at `motionScale × controlsMotionScale`, so `--motion 0` in tests still turns animation off.
- The renderer does not import the host-layer module. Without it (an older tick-tock-controls) the host logs it and the controls keep the standard speed.
- The Timepiece's own motion (dodge, bead, fans) still follows only `--motion`. A `[Timepiece]` speed key, after the shell settings list's "the Timepiece" effect, is a later step.
- Test: e2e `show` starts with `[Animation] AllEffects=slower` and checks `ControlsMotionScale` (a new test property) is 2.

## The renderer test with hover-opened submenus (pins round 7): merged (tick-tock-timepiece#54)

- **Found** by tick-tock-shell#35 on Debian 13 (Qt 6.8): `homeMenuDrawnHere` saw "Konsole" for "Apps|Windows|Power". Qt Quick sends a hover at its last known pointer position as the scene changes. A position left over a slice by an earlier test aimed Apps, and since tick-tock-pie-engine#25 hovering opens a submenu.
- **Fix:** the test rests the pointer on the clock (the fan's dead zone) before it clicks.
- **Also found there:** a binding loop on `liveStatusDescriptions` (#42). Its change handler called `pie.setDescription`, which changes what the binding reads. The descriptions are now sent once the binding settles (`Qt.callLater`), and `statusPieControls` fails on any binding-loop warning.
- Checked: Debian 13 (Qt 6.8, on the Dell, in a container), renderer 30 of 30; lab `arch-plasma`, renderer and e2e `statuspie`.

## The Timepiece's own animation speed: merged (tick-tock-timepiece#55 and #58)

- **`[Timepiece] TimepieceSpeed`** in `ticktockrc`: the shell settings list's "the Timepiece" effect, with tick-tock-themes' values (off, faster, fast, standard, slow, slower). Absent or empty, it follows `[Animation] AllEffects`, which is read and never written. Standard is today's look (maintainer, 2026-12-01).
- **The host** reads both through `TimepieceSettings`, follows changes live (`KConfigWatcher`), and sets the renderer's `motionScale`: off 0, faster 0.5, fast 0.75, standard 1, slow 1.5, slower 2. `--motion` still overrides it (tests).
- **What it scales:** The Timepiece's motion (moving out of the way, the bead, the sliver, the drag's glide, the hand, the peek).
- **What it doesn't:** the pies and the controls have speeds of their own. The pies' PieView `motionScale` is no longer set: the engine's default follows `[Pie]` and `[Animation]` from tick-tock-pie-engine#36, and is 1 before it. The controls keep `AnimationSpeed`. Only `--motion` (tests) sets all three, through the renderer's `motionOverride`; -1 is never passed to an engine.
- **Test:** e2e `show` restarts without `--motion` and checks that `AllEffects=slower` gives 2, then `TimepieceSpeed=fast` gives 0.75, while the controls stay at 2.

## One pie at a time (tick-tock-pie-engine#35): merged (tick-tock-timepiece#56 and #57)

- From tick-tock-pie-engine#35, opening any pie closes every other one across the session: `closed(Dismissed)`, nothing run, and a control open in it closes too.
- The Timepiece lets go on that signal, as on any dismiss. Everything hangs on `pie.open` and `onClosed`:
  - the whole-surface input region, the key surface and `PieInputArea`;
  - the held state, the open pie's name and the list hold.
- New renderer test `closedFromElsewhereLetsGo`: the home fan held by a press and the status fan are closed from outside. Nothing runs, the release after it does nothing, input goes back to the footprint, and the band opens its pie again.
- Lab `arch-plasma` with tick-tock-pie-engine#35 (a26d0de): all 27 tests pass.
- **A late tray menu** (it opens when the app answers): it does not open if another program's pie opened while it was read, because opening it would close theirs. While a pie is open its process owns `org.ticktock.ActivePie` (docs/one-pie.md), and `ActivePieWatch` in the host counts the times that name went to another process. The Timepiece's own pies don't count. Test: host `tray-host` `noticesAnotherProgramsPie`.

## The clock's strokes under the pie navigation rule (tick-tock-pie-engine#39): checked, test added

- The rule (maintainer, 2026-12-01): movement alone never opens a submenu or chooses. A submenu opens only on a click or on the release of a held press, as a new pie where it happened. Out and back to the hub, then release, cancels.
- Lab `arch-plasma` with tick-tock-pie-engine main (f31d5bb): all 27 tests pass unchanged.
- `homeMenuDrawnHere` now also checks the clock's strokes:
  - a held stroke from the clock far past Apps opens nothing until the release on Apps opens its submenu;
  - out to Power and back to the clock, then release, cancels and runs nothing;
  - a click still leaves the fan open (rule 4.2).

## No pie flash under a modifier drag (open point 45, on the clock): built, in review

- **Before:** a Meta-drag (or Alt-drag) from the clock opened the home pie on the press and closed it on the first move. The surface learned the modifier only once it had the keyboard.
- **Now:** the clock takes the keyboard while the pointer is over it (since tick-tock-timepiece#32), so the press knows the modifier.
  - With the move modifier held, the press opens nothing.
  - Moved past the drag distance, it moves The Timepiece as before.
  - Released without a move, it was a click: the fan opens then, as after a click.
  - The status band does the same when it knows the modifier at the press (open point 45 keeps the rest).
- **Tests:**
  - e2e `modifierdrag`, for Meta and Alt: no fan opened during the drag (new test property `FansOpened`), and a click with the modifier opens home;
  - renderer `modifierDragMovesAtOnce`: no pie on the modifier's press, and the click case.

## The status bands take the keyboard on hover (open point 45, maintainer decision): built, in review

- **Decision** (maintainer, 2026-12-01, option a): the status bands take the keyboard on hover, like the clock, so a Meta-drag from a band never flashes the status pie. Keys typed while the pointer rests on a band go to The Timepiece, which the maintainer accepts.
- **Built:**
  - A `HoverHandler` on each band that holds a status glyph counts as "the pointer takes the keyboard" (`pointerOnStatusBand`), next to the clock.
  - It uses the same rules as the clock: given back on leave, when a pie opens and on a focus loss.
  - Keys there go where the clock's go (its zoom keys).
- **Tests:**
  - e2e `modifierdrag`, for Meta and Alt: the band holds the keyboard under the pointer, and a modifier drag from it moves The Timepiece with no fan opened;
  - renderer `modifierDragMovesAtOnce`: the band takes and gives back the keyboard, and its modifier press opens no pie.
- **Found in the nested KWin:** a single fake-input jump onto the surface sends only an enter, and Qt Quick updates hover on the next motion. The test arrives in two steps, as a pointer does.

## Unknown values not read aloud (AT-SPI survey): built, in review

- **Found** by the integration session's AT-SPI survey: the status fan draws "…" for a value not known yet ("Battery, …"), and a screen reader said "ellipsis".
- **Now:** an unknown value is sent with an empty `accessibleDescription` (an optional menu item field from tick-tock-pie-engine#43; themes' ThemedLook follows), so "…" stays as drawn text only.
  - At the open, through the menu.
  - While the pie is open, through `setDescription(path, "…", "")`. A known value goes as before and is spoken as drawn.
- **Older engines:** no `hubAccessibleDescription` means the old two-argument call, and the menu field is ignored.
- The dial's "Not available" (tick-tock-controls) reads correctly and stays (integration session).
- **Test:** renderer `unknownValuesAreNotSpoken`, skipped on an engine before #43. With no network source, Wi-Fi draws "…" and speaks nothing, at the open and live; once known it is drawn and spoken alike.

## Tray Size and Order (maintainer decision 2026-12-04): built, in review

- **Size**, `[Timepiece] Size`: `theme` (default), `small` 0.85×, `large` 1.25×, `larger` 1.5×. It scales the clock, bands and core on top of zoom; fans keep their own zoom.
- **Order**, `[Timepiece] IconOrder` (status ids and tray app keys; empty is the usual order). The Tray pie's Order slice holds one slice per shown icon with Move earlier and Move later.
- `[Timepiece]` changes written elsewhere (Placement, Face, AlwaysShow, Size, IconOrder) now apply live.
- Tests: renderer `sizeAndIconOrder`; e2e `show` writes Size and IconOrder with `kwriteconfig6 --notify`.

## Editable static pies (maintainer decision 2026-12-04): built, in review

- The status fan (`timepiece-status`) and the Tray fan (`timepiece-tray`) follow tick-tock-themes' `docs/pie-layouts.md` (themes#51): descriptors installed to `share/tick-tock/pies/`, layouts read from `ticktockrc` `[Layouts]` and followed live (applied at the next open).
- Slot i is the i-th from the fan's start. Fixed: Tray's Configure…. A gap is an empty, disabled slot (PLACEHOLDER).
- The home fan is tick-tock-home's pie (`home`); the Timepiece's placeholder home menu has no descriptor.
- Test: renderer `storedPieLayouts`.

## The Tray pie's Notifications ring (maintainer decision 2026-12-04): built, in review

- **Ring:** Do not disturb (flip, over `org.ticktock.Notifications`), Hide delay (a dial on `[Notifications] HideDelay`, written with Notify) and "Notification settings…" (`systemsettings kcm_ticktock_notifications`, else `kcmshell6`).
- The hide delay binding is available while `notificationssettings.kcfg` is installed. themes' `SettingBinding` does not take String keys, so the host has its own.
- The dial steps through 3, 5, 8, 10, 15, 30 and 60 s. "Until dismissed" cannot be a dial value: it shows as the description, and only the settings page sets it.
- Test: renderer `trayNotificationsRing`.

## The intermittent e2e `show` failures: found and fixed, in review

- `order-live`, `size-back` and `stored-layout` failed now and then on the Dell. Cause: `kwriteconfig6 --notify` can exit before its D-Bus signal is sent (12 of 100 lost, counted with `dbus-monitor`), so The Timepiece never heard of the write. The test now writes, then sends the signal with `gdbus` (100 of 100).
- Also fixed, found while looking: `saveSettings` wrote everything The Timepiece showed on any controller change, which could put old values back over keys just written elsewhere. It now saves only what changed in The Timepiece.

## The pie's close motion shows (tick-tock-pie-engine#57): checked, test added

- The Timepiece never hides its `PieView` on `closed`: the surface stays mapped and only state (`openPie`, the held flag, the input region) resets at once. So the fold and the selection flash play with no code change.
- Renderer test `closeMotionStaysOnScreen` (skipped on an engine before #57): after a dismiss the view is `closing` and shown, then `closeFinished` arrives. With themes main, a frame half way through shows the fan folding.

## Next


## Decision log

Decisions on former open points (numbers kept), cited "maintainer decision, 2026-11-30" until the artbook carries them.

- **31, the status pie** (maintainer decision, 2026-11-30):
  - Wi-Fi and Bluetooth are flip slices: choosing one toggles it on or off, and holding it open shows a list of networks or devices to pick from, through tick-tock-controls' flip slice and `ControlHost`.
  - Tray apps opens a list of every tray app, hidden ones included.
  - Built.
- **35 to 37, the drag** (maintainer decision, 2026-11-30): both ways are supported.
  1. Press and hold still for 600 ms: the pie closes, and The Timepiece follows the pointer and snaps to the nearest of the ten placements. The same hold is used for touch and pen. Built.
  2. A modifier plus press-drag moves it at once, while a plain press still opens the pie. The modifier is Meta, or Alt if KWin's own Meta-drag window move takes the press on the layer surface. Built: Meta works; Alt is a setting.
  - "Any spot" is the nearest of the ten placements (36).
  - The drag's look and timings stay as the placeholders (37).
- **42, the home pie from the clock** (integration decision, 2026-11-30): The Timepiece draws the home fan itself, so a press-drag-release stroke from the clock works (rule 4.2). tick-tock-home provides `Menu() -> s` (the home menu as menu format version 2, with stable slice ids, built when called) and `Activate(s path) -> b` (it runs the leaf; false for an unknown or dimmed one).
  - Use them when tick-tock-home has them.
  - Fall back to `SummonAnchored` when only that exists, and to the placeholder home menu when neither does.
  - Built.
- **39, the tray peek** (maintainer decision, 2026-11-30): only that tray icon appears, at its usual spot in the band, on an overlay-layer surface above the full-screen app. It fades after the attention ends. Built.
- **32, the microphone glyph** (maintainer decision, 2026-11-30): built for release 1. It shows while any app captures audio, from PipeWire's capture streams (or WirePlumber's view of them), placed after Volume. Built.
- **19, more than one screen** (maintainer decision, 2026-12-01): notifications follow The Timepiece's screen; The Timepiece adds a `Screen` property. Built.
- **46, the Wi-Fi list while it loads** (maintainer decision, 2026-12-01): open an empty list with a spinner until the scan is in; don't show the last list. Built, with the pie engine's busy item (see its section).
- **18, settings storage** (maintainer decision, 2026-12-01): hybrid; KConfigXT-generated classes, all in one `~/.config/ticktockrc`; the Timepiece's zoom keys migrate. Built (see its section).
- **1, the clock click** (maintainer decision, 2026-12-01): The Timepiece owns the click on the clock (rule 4.2). tick-tock-input's "click or tap the clock" lines stay as documentation.
- **Corner fans** (former open points 10 and 21; maintainer decisions 7 and 8 and the overnight calls, 2026-12-01): confirmed as built. In a corner placement every fan is a quarter fan, from the clock and from a band alike (rule 4.2), and a fan flips to the side with room only when it would be cut off.
- **47, the KWin patch** (maintainer decision, 2026-12-01): the maintainer files it from `patches/kwin/`. The workaround (the key surface) stays until it lands.
- **The Tray pie's Notifications slice** (maintainer decision, 2026-12-04): a ring with Do not disturb, the hide delay and Notification settings…. Built.
- **Tray Size and Order** (maintainer decision, 2026-12-04): accepted as proposed. Built.
- **40, the tray settings' Per screen and On a schedule** (maintainer decision, 2026-11-30): build both.
  - Per screen: the screens on which the app's icon may show or peek; the default is all.
  - On a schedule: one or more time ranges with weekdays during which the chosen visibility applies. Outside them it falls back to the default.
  - Both are saved next to Visibility and FullScreen (now in `ticktockrc`, `[Timepiece][TrayApps][<key>]`).
  - The window stays a marked placeholder with plain controls; the data model is kept simple and documented.
  - Built (see its section).

- **Artbook 5.12 and 5.13** (approved by the maintainer as final, 2026-11-30):
  - 1, dodge ties: counterclockwise, as built.
  - 4, covering: application windows on the same screen and desktop; a dialog counts as its parent; skip-taskbar windows, menus, tooltips, notifications, shell surfaces and overlaps of 8 px or less don't count. Built.
  - 7, the re-bead delay: 6 s, fixed, not a setting.
  - 38, a dropped bead stays where it lands and opens there, as built.
  - 3, the sliver lies on the edge The Timepiece sat on, as long as it and in its place, as built.
  - 34, 43 and 44: the live values, the lists' wording and choosing a tray app are final as built. Do not disturb and Night light are flip slices; holding Night light opens its pad. Built.
  - 37, the drag's look: faint dashed outlines of the ten placements (400 × 80 px), the nearest lit amber; the clock's ring fills during the 600 ms hold; a 280 ms glide on release. Built.
  - 41, the tray settings: the layout of plate p. 98, with columns Shows, When (Always, Per screen or On a schedule: one choice) and In full screen, time ranges with weekday dots, screen chips, and "(not running)". Built.
  - 46, the peek: a glass disc of radius 24 px (fill rgba(14,17,24,0.9), rim rgba(255,255,255,0.22)), the attention dot (radius 6 px, #FFB23F), a 280 ms fade in, and a fade out once attended. Built.
  - 32 (amber): the microphone glyph is amber while any app records. Built.

- **Fans without room** (maintainer decision, 2026-11-30, adding to rule 4.2): "when the clock is on a corner or edge that leaves no space for the fan to be shown fully, the fan switches position, like the recall." Corners keep rule 4.2's quarter fan and edges the half fan. Only a fan that would be cut off by the screen (a high zoom, a small screen) shifts along the edge past the clock, or flips to the side with room. Built.
- **Zoom on The Timepiece** (maintainer decisions, 2026-11-30):
  - Rule 1.15 applies to The Timepiece too: zoom scales the clock, the bands, the core pill and the fans it opens, and changes nothing else.
  - "Remember everywhere": one remembered zoom per device, shared by every pie and The Timepiece. tick-tock-pie-engine builds it.
  - "Also on the bare clock": Ctrl and the wheel, a pinch, or Ctrl and plus or minus over the clock zoom it with nothing open; tick-tock-input adds the matrix row.
  - Built (see its section), with TEMPORARY seams until those two land.
  - Updated (2026-12-01): every pie and The Timepiece remember their **own** zoom, per element and per device: the clock its own, each of its fans its own. It is an accessibility setting: kept reliably, never reset silently, followed live.
- **45, the status bands take the keyboard on hover too** (maintainer decision, 2026-12-01): like the clock, so a Meta-drag from a band never flashes the status pie; keys typed while hovering a band go to The Timepiece. Built.
- **The clock takes the keyboard while the pointer is over it** (maintainer decision, 2026-12-01). On Wayland a wheel carries no modifiers, so Ctrl and the wheel, and Ctrl with plus or minus, need the keyboard. It is held only while the pointer is over the clock itself, with no pie open and nothing dragged, and given back on leave, when a pie opens, and on any focus loss. Trade-off: keys typed while the pointer rests on the clock go to the clock. Related: open point 45 (the surface learns modifiers only once it has the keyboard). Built.

## Met interface needs

Kept for the record; nothing left to do here.

- tick-tock-themes: `[Timepiece]` in the ticktockrc group list (tick-tock-themes#28).
- tick-tock-pie-engine: pies follow their own speed setting (#36); one pie at a time, with `org.ticktock.ActivePie` (#35).
- tick-tock-notifications: the recall button's count and clicks (tick-tock-timepiece#4, #43). tick-tock-windows: the overview button (tick-tock-timepiece#23).
- tick-tock-pie-engine: busy items, `busy: true` (#32). The Wi-Fi list shows its spinner while the scan is on its way (decision 46).
- tick-tock-notifications: `DoNotDisturb`, `DoNotDisturbChanged(b)` and `SetDoNotDisturb(b)` on `org.ticktock.Notifications` (notifications#13). Do not disturb goes over D-Bus (former open point 28).
- tick-tock-pie-engine: the anchored, hubless fan (tick-tock-pie-engine#3); the remembered zoom per key and the zoom key on `summonFanJson` (#10, used since tick-tock-timepiece#33).
- tick-tock-pie-engine: its sizes readable from QML, `PieController.metrics` (#16). The Timepiece reads `radius`, `zoomStep`, `minZoom` and `maxZoom` from it instead of mirroring them; the old numbers stay only as fallbacks for an engine from before #16.
- tick-tock-pie-engine: `PieController.setDescription(path, text)` (#18). The status pie's slice descriptions follow their sources while it is open (former open point 24).
- tick-tock-input: matrix format 5, zoom over the bare clock (tick-tock-input#12).
- tick-tock-shell: WirePlumber and PipeWire in `ci/install-deps.sh` (tick-tock-shell#17). Checked in the lab on 2026-12-01: the 6.6 LTS image's build finds `libwireplumber-0.5`, so the microphone glyph is built there too.

## Open points

Questions the design documents do not answer; each has a marked placeholder in code (`PLACEHOLDER` or `GUESS` comments).

2. **"Nearest" is measured between the clock's spots round the screen's perimeter.** The study says only "nearest first along the edges". From a corner, the side placement in the same corner is nearest.
5. **While one of its pies is open, The Timepiece holds still** (no dodge or bead under the pointer); it decides again when the pie closes.
6. **Media matching:** an MPRIS player belongs to a window by process id, or by `DesktopEntry` against the window's app id (see the check above).
8. **Layout of the core and bands** (plan section 10: "icon order and odd-icon side"):
   - Centered: the recall button sits left of the clock and the overview button right of it, then the bands outside. The status and tray icons are one list, split evenly, with the extra one on the left.
   - Aligned: clock, recall, overview, then one band, mirrored at the right or bottom end.
   - Which band is "the status band" when both hold status glyphs, and how the status band and the tray band (rules 4.13, 4.15) relate when icons are split across both sides: any band holding a status glyph opens the status pie.
9. **The status pie has no hub**, like the clock's fan (it "rests on the inner edge like the clock's fan", rule 4.13): hubless, with the plate past the apex. Tray app pies keep a hub naming the app (rule 4.14).
11. **Clicking the clock or band whose pie is open closes it**, like a Start button; clicking the other one switches pies. The engine's rule for a click on the home pie's own hub is to do nothing (engine open point 7).
12. **Which status glyphs always show by default** (rule 4.12: "people choose"): none is named. The placeholder shows Volume so there is one status band.
13. **Sizes and the pills' details** (PLACEHOLDERS; the plates draw the shapes but give no values):
    - Sizes: clock 44, bands 24 and the core pill 30 thick (the plates' proportions, 0.56 and 0.70 of the clock), core buttons 32 long, icons 28, band padding 6, edge margin 6, sliver line 3, the bead's faintness 0.4. The plates are not at 1:1, so the clock's real size is not given.
    - Not given either: the bands' outer-end curve, the ticks' spacing and lengths (every 6 px, a long one every fifth), the gap between the bands and the core, and how a dimmed overview button looks.
    - The recall and overview glyphs (a speech bubble and a window grid on the plates; letters here) have no icon names.
    - Plate 3, "Clock, core and bands" (p. 87), is not among tick-tock-shell's plate images; it was matched from pp. 92 and 103.
    - Only Ember is drawn: how the pills look in other themes belongs to tick-tock-themes.
    - The amber's shade is also a placeholder.
14. **The clock faces' details:** the default face is classic, the one plan section 10 says is drawn. All five faces are built (tick-tock-timepiece#3, rule 4.3, plate p. 85), but each with a placeholder look: the ticks' and numerals' sizes and the digital face's type are not given (see 13).
15. **Which screen The Timepiece is on** with several monitors: the primary screen for now. It reports that output as `Screen` (decision 19).
16. **Toolchain and names** from M0 still stand (CMake package `TickTockTimepiece`, QML URI `org.ticktock.timepiece`). There is now also a program, `tick-tock-timepiece`, with desktop file `org.ticktock.Timepiece.desktop` and D-Bus name `org.ticktock.Timepiece`.
18. **Radio items in a tray app's menu** are flip slices of their own. DBusMenu does not name a radio group, so they are not one slice with its options in a ring (rule 2.27).
19. **Always show and the per-app visibility setting:** Always show counts as "always", except when the app is set to "never".
20. **Which band right-click opens what:** a band holding a status glyph opens the status pie (rule 4.13). A band of tray icons only opens the Tray pie on a right-click (rule 4.15). A tray icon's own right-click opens its app's pie (rule 4.14).
22. **The wide digital face on a side edge:** decided by the maintainer on 2026-12-16 (docs/status/2026-12-16-face-beads.md): a capsule standing along the edge. No plate shows it yet.

25. **The dial near the edge:** tick-tock-controls moves it just far enough to stay whole on screen (its open point 11). From the status band it covers The Timepiece's bands while open, drawn over them.
26. **Night light off in System Settings:** the flip shows off, and turning it on does nothing. Nor does it lift another program's inhibition. Turning night light itself on would mean changing KWin's settings, which is not done here.
27. **Power profile names** (PLACEHOLDER, English): Power save, Balanced, Performance. Battery's slice shows the charge ("81%", "charging"), or the current profile with no battery. With no profiles offered, it is a placeholder.
29. **The wheel and keys on an open control** follow tick-tock-input's matrix rows now (`PieInputArea`), as everywhere else.
30. **Move as a reel:** ten placements are more than eight, so Move opens as the A to Z reel (rule 2.15), not as a radio ring (rule 2.27). Plate p. 93 does not show Move open.
32. **Status glyphs** (the microphone is decided and built; see the decision log). Built: Volume, Microphone, Network, VPN, Battery, in that order. Still open:
    - whether Bluetooth off, or Wi-Fi off while on Ethernet, counts as "off" (taken as no);
    - a slice-level glyph per connection type;
    - (GUESS) an app capturing a speaker's monitor, such as a screen recorder taking desktop sound, counts as capturing audio; paused streams and level meters do not.
33. **"Offline"** is NetworkManager's State below "connected (local)" (a guess). A captive portal or limited connectivity does not count as offline.
41. **Tray settings wording and window**: decided in artbook 5.13 (plate p. 98) and built. Still PLACEHOLDER: the empty state "No tray apps", and a new schedule's first range. Former placeholder wording: "Tray settings", "Shows", "When", "Always", "When it needs attention", "Never", "In full screen", "Per screen", "On a schedule", "Screens", "Schedule", the weekday names, "to", "Remove", "Add a time", "(not running)"; also the new schedule's first range, weekdays 09:00 to 17:00. Kept apps that are not running are listed by key, since their title is not known.

## Interface needs

- **tick-tock-home-search:** none open. `org.ticktock.Home` `Menu()`, `Activate(path)` and `SummonAnchored` are merged (tick-tock-home-search#6), and The Timepiece uses them (decision 42).
- **tick-tock-pie-engine:** none new. The tray app pie and the Tray pie use menu format version 2 (flip slices), which is merged.
- **tick-tock-pie-engine (accepted in principle by the integration session, 2026-11-30; on the engine's follow-up list):** a flip slice that also holds a list: `control: {type: "flip"}` with `items` that open on press and hold (decision 31). The Timepiece detects the hold itself until then (the `listHold` timer in Timepiece.qml). It is a shared-interface change, so it is for the engine and integration sessions to decide.
- **tick-tock-controls:** none new; the status pie uses `ControlHost`, `ControlLayer`, `OutputVolume` and `ScreenBrightness` as merged.
- **tick-tock-shell (integration build):** pass `TICKTOCK_CONTROLS_QML_DIR` (or build tick-tock-controls first), like `TICKTOCK_PIEENGINE_QML_DIR`, so the renderer and e2e tests run there.
- **tick-tock-input:** PieInputArea is used as merged (matrix format 7 since tick-tock-input#19). Still wanted, for rule 4.21: home opened without a pointer brings a hidden Timepiece back, so it needs a signal saying the home pie opened without a pointer.
- **tick-tock-shell (lab):** a render node in the lab guest (`in-container.sh` already passes `/dev/dri/renderD128` when the guest has one; the guest's 3D is the maintainer's host change, `docs/LAB.md` there) (the full kernel with `vgem`, or a virtio-gpu device) and `--device /dev/dri` in `in-container.sh`. Then nested KWin composites and the e2e tests no longer need `TICKTOCK_TIMEPIECE_COMMIT_STATE`. The integration build should also start passing `TICKTOCK_PIEENGINE_QML_DIR` (or build the engine first), so this project's renderer and e2e tests run there.
- **tick-tock-shell (standing rules):** the host layer now also needs libtaskmanager (plasma-workspace), KF6 Config and wayland-client. Qt's private Gui headers are optional, for the e2e tests only. `CLAUDE.md`'s "Requirements" line is the integration session's to update. CI's `with-plasma` job installs `plasma-workspace` and `wayland` for it.

## Behind is a fade (2026-12-04)

- Going behind a fullscreen app fades the whole Timepiece out and unmaps it only then; coming back maps it and fades in.
- Bluetooth's off and connected states use `tt-bluetooth-off` and `tt-bluetooth-connected` (themes#78).

## One object in motion, and the bead at 75 % (2026-12-04)

- The pills, icons and core buttons flew to the screen corner when folding (their folded rectangle was 0,0) and each part animated alone. Now one transition carries the clock and every part's rectangle relative to it: they move, morph and fade together.
- Rule 4.22: the bead is the clock at 75 %, input and hover area included.
- Frames of dodge, corner turn, bead, sliver and behind were checked from offscreen renders on the Dell; not yet by eye in a live session.

## No dodge in a live session (2026-12-04)

- Cause: KWin matches a client's executable against the full path of `Exec=`; the bare `tick-tock-timepiece` never matched, so the window-management protocol was refused and The Timepiece saw no windows. The end-to-end tests skip the permission check, so they could not see it.
- Fixed: the desktop file is configured with the installed full path (test `host.desktop-file`); presence changes log one info line each, with the reason.
- `[Timepiece] MoveModifier` now applies live (plan task 6.3).
## Bluetooth indicator and one pie per indicator (maintainer, 2026-12-04)

- Bluetooth shows in the status band whenever BlueZ has an adapter, and comes and goes with it: faint while off, with the number of connected devices on it.
- A click or press-drag-release on an indicator opens that indicator's pie: Wi-Fi (switch, networks, settings), Bluetooth (switch, devices, settings), Volume (dial, Mute, outputs, settings), Microphone (Mute microphone, settings), VPN (Disconnect, settings), Battery (power profiles, Brightness, settings).
- The status pie (rule 4.13) stays: a right-click on the band or an indicator, or a click on the band beside the icons.
- Open for the design documents: rule 4.13 still says a click on the status band opens the status pie; no plate draws the indicator pies.
- Themes: glyphs wanted for Bluetooth off and Bluetooth connected (until then: faint `tt-bluetooth` and a count).
- Not covered by a test: `AudioDevices` (outputs, default output, mute) against a real PipeWire.

Hand check on the Dell (it has Bluetooth hardware):

1. The Bluetooth glyph is in the band; switching Bluetooth off dims it; connecting a device shows 1 on it.
2. Its pie lists the paired devices; choosing one connects or disconnects it; Bluetooth settings opens.
3. Volume pie: the outputs are listed, choosing one moves the sound; Mute silences it.
4. Microphone (while an app records) mutes; VPN Disconnect ends the VPN; the settings slices open their pages.

## Show desktop (2026-12-04)

The home pie's Table slice puts KWin into "show desktop", which hides every
window but the desktop and docks: The Timepiece vanished.

- The Timepiece's surface and its keyboard surface now have the layer-shell
  scope `dock`, so KWin keeps them. The keyboard surface needs it too:
  activating it on hover otherwise ends "show desktop".
- Windows hidden by "show desktop" no longer make The Timepiece move, fold or
  hide (`KWindowSystem::showingDesktop`; new link to KF6::WindowSystem).
- The tray peek's surface keeps its own scope: it only shows above full-screen
  apps.
- Checked nested on the Dell (e2e `behind`): shown desktop keeps it placed and
  clickable, a fullscreen window still unmaps it.

Interface note: KWin now reports The Timepiece's windows as docks (window
type), no longer with the scope `tick-tock-timepiece`; match them by resource
class `tick-tock-timepiece`.

Not checked: the real Table slice, and the Overview effect's treatment of docks
(hand checks).

## Ticks and icon size (2026-12-05)

Maintainer's live test: ticks on the wrong side, icons too big.
- The clock's ticks run along the inner edge of both bands (upper for a bottom
  placement; mirrored for the other edges), as on the bird's-eye plate.
- Band glyph boxes are 0.56 of the pill (0.46 for tray pictures), core button
  icons 14 px at the 44 px clock: the drawn icon is about 42 % of the pill
  (plate: 36 to 42 %, measured).

## Anti-aliasing sweep (2026-12-05)

Every rectangle (pills, band ticks, core pill, bead and sliver parts, tray
peek, face plates and bars, dots, outlines) is antialiased, and tray pictures
are smooth with mipmaps. Shapes were already on the curve renderer; rotations
use centred origins (checked: the body turns about the clock, faces about
their centre); band glyphs are the themes' ThemeIcon (a painted item,
antialiased). No window-wide MSAA.

## Plate shape: band ends and ticks (2026-12-05)

Band ends are chamfered to a blunt point (0.8 of the pill long, nose 0.4 of its
height) as on the bird's-eye plate, and the ticks run the whole inner edge up to
the chamfer. The core pill stays a round-ended pill (maintainer decision on the
Dell, 2026-11-30) until the maintainer says the plate's trapezoid is wanted.

## Crash recovery (phase 7.2, 2026-12-06)

The Timepiece restarts itself after a crash (`KCrash::AutoRestart`, as
tick-tock-home does; optional at build time, found as KF6Crash): the autostart
unit has Restart=no, so before this a SIGSEGV left no Timepiece. The new run
waits up to 10 s for the old one to release `org.ticktock.Timepiece`. Placement,
face and the rest come back from ticktockrc, and the windows are read again, so
dodge, bead and sliver are recomputed. Nested e2e `crash`: SIGSEGV, back in
about 2.7 s on the same placement, one real action (opening the home pie)
works. Seen: a second SIGSEGV some 4 s after a restart restarts again, so
KCrash's own guard does not stop a loop at that spacing (decision for the
integration session: a rate limit is not added here).

## The clock's drop shadow (2026-12-06)

Plate ct-states: a soft shadow under the clock, drawn by a MultiEffect blur of a
static disc kept in a layer (the hands never touch it, the bead's and fade's
opacity apply to the finished texture). Colour: the theme's `shadow`
(ThemePalette.shadow, 45 % black in Ember); there is no theme token for the
clock's blur or offset, so 0.22 and 0.06 of the clock's size are PLACEHOLDER
constants; they are now the fallback for the theme's `shape.clockShadow`
(tick-tock-themes#97), read as `ActiveTheme.theme.shape.clockShadow`. Software-GL render timing of the bead e2e,
without and with: average render 6.3 ms and 5.3 ms, longest 67 and 80 ms (the
first frame); no real-GPU measurement.
works. The restart-loop guard (phase 7.2 convention): KCrash alone restarts for
ever, so after 3 restarts within 60 s (times in
`$XDG_RUNTIME_DIR/tick-tock/tick-tock-timepiece.crashes`) the run starts without
AutoRestart, logs one line, and the next crash stays down. Nested e2e `crash`
covers it.

## e2e crash on a machine without DrKonqi (2026-12-06)

The integration CI (Arch, no DrKonqi) failed `crash`: a signal sent with `kill`
is returned from by KCrash's handler when no DrKonqi starts, so the guarded run
was never killed. The test now makes a real fault (`CrashForTests` on D-Bus,
only with `TICKTOCK_TIMEPIECE_TEST_CRASH` set), follows the bus-name owner
rather than `pgrep`, and waits 11 s before each crash: without DrKonqi KCrash
itself does not restart a run that crashes a few seconds after starting (with
DrKonqi it does, which is why the guard is ours). Checked on the Dell with
DrKonqi hidden (unshare, bind mount), with it, and under 4 busy loops.
