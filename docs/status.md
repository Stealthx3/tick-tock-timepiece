# Status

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

## Milestone M4 (The Timepiece): built, in review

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

## Next

- Review and merge this pull request and tick-tock-pie-engine#3. tick-tock-shell then moves both pins.
- The rest of 5.6, in the order the plan gives:
  - tray icons from the StatusNotifierWatcher, with their own pies over libdbusmenuqt;
  - the Tray pie;
  - drag to move, and dragging the bead to an edge;
  - the five faces;
  - wire recall (tick-tock-notifications) and the overview button (tick-tock-windows);
  - live status values and controls from tick-tock-controls;
  - the home pie's menu from tick-tock-home-search.
- Route an open pie's input through tick-tock-input's `PieInputArea`, not straight into the engine's pointer intents.
- Use libclock's `AlignedTimer` (`org.kde.plasma.clock`, plasma-workspace) for the time in the host instead of the renderer's own minute timer.

## Open points

Questions the design documents do not answer; each has a marked placeholder in code (`PLACEHOLDER` or `GUESS` comments).

1. **Dodge ties: the plate and the motion studies disagree.** Plate p. 94 checks bottom right before moving to bottom left, which is counterclockwise first. The dodge study's guess says "clockwise first on a tie", which from bottom center is bottom left first. The plate is followed (`defaultTieBreak` in `placement.h`); route to the artbook and motion owners.
2. **"Nearest" is measured between the clock's spots round the screen's perimeter.** The study says only "nearest first along the edges". From a corner, the side placement in the same corner is nearest.
3. **The sliver's "single window":** read as "the topmost window on The Timepiece's screen is fully maximized and its app is playing". Not covered: two maximized windows; media in a window that is not on top; audio from an app with no window. Also open: **which edge** the sliver sits on. It keeps the placement it had: the default one, or wherever it had dodged or beaded.
4. **What counts as covering a window:** any overlap of The Timepiece's footprint with a window that is not minimized and is on the current desktop and activity. Undecided: skip-taskbar windows (libtaskmanager leaves them out), dialogs, and a small overlap.
5. **While one of its pies is open, The Timepiece holds still** (no dodge or bead under the pointer); it decides again when the pie closes.
6. **Media matching:** an MPRIS player belongs to a window by process id, or by `DesktopEntry` against the window's app id (see the check above).
7. **The re-bead delay: 6 s** (shell settings list guess; case study p. 49). Whether it is a setting is open (plan section 10).
8. **Layout of the core and bands** (plan section 10: "icon order and odd-icon side"):
   - Centered: the recall button sits left of the clock and the overview button right of it, then the bands outside. The status and tray icons are one list, split evenly, with the extra one on the left.
   - Aligned: clock, recall, overview, then one band, mirrored at the right or bottom end.
   - Which band is "the status band" when both hold status glyphs, and how the status band and the tray band (rules 4.13, 4.15) relate when icons are split across both sides: any band holding a status glyph opens the status pie.
9. **The status pie has no hub**, like the clock's fan (it "rests on the inner edge like the clock's fan", rule 4.13): hubless, with the plate past the apex. Tray app pies keep a hub naming the app (rule 4.14).
10. **Fans in a corner placement:** every fan is a quarter fan, from the clock and from a band further along the edge alike. Rule 4.2 says only "in a corner it opens as a quarter fan".
11. **Clicking the clock or band whose pie is open closes it**, like a Start button; clicking the other one switches pies. The engine's rule for a click on the home pie's own hub is to do nothing (engine open point 7).
12. **Which status glyphs always show by default** (rule 4.12: "people choose"): none is named. The placeholder shows Volume so there is one status band.
13. **Sizes:** clock 44, pills 32, core buttons 32, icons 28, band padding 6, edge margin 6, sliver line 3, the bead's faintness 0.4. The amber's shade is also a placeholder. No document sets them; tick-tock-themes owns the look.
14. **Default clock face:** plan section 10 says the classic face is the one drawn; the placeholder draws two hands. The five faces are not built yet.
15. **Which screen The Timepiece is on** with several monitors: the primary screen for now.
16. **Toolchain and names** from M0 still stand (CMake package `TickTockTimepiece`, QML URI `org.ticktock.timepiece`). There is now also a program, `tick-tock-timepiece`, with desktop file `org.ticktock.Timepiece.desktop` and D-Bus name `org.ticktock.Timepiece`.

## Interface needs

- **tick-tock-pie-engine:** the anchored, hubless fan. Proposed in [tick-tock-pie-engine#3](https://github.com/Stealthx3/tick-tock-pie-engine/pull/3). It adds no menu-format change.
- **tick-tock-home-search:** the home pie's menu (a menu document, or a way to open the home pie anchored at the clock), and running what is chosen in it. Until then a placeholder menu with the shell settings list's eight default slices is used, and choices are only logged.
- **tick-tock-controls:** the status pie's live values and controls: the dial for Volume and Brightness, flip slices for Do not disturb and Night light, and power profiles for Battery (rule 4.13). Also the status sources (network, audio, power) for the glyphs (rule 4.12).
- **tick-tock-notifications:** the recall button's count and what clicking it does. **tick-tock-windows:** the overview button.
- **tick-tock-input:** how a component other than the summoned pie routes an open pie's input through `PieInputArea`. Also rule 4.21: home opened without a pointer brings a hidden Timepiece back, so it needs a signal saying the home pie opened without a pointer.
- **tick-tock-shell (lab):** a render node in the lab guest (the full kernel with `vgem`, or a virtio-gpu device) and `--device /dev/dri` in `in-container.sh`. Then nested KWin composites and the e2e tests no longer need `TICKTOCK_TIMEPIECE_COMMIT_STATE`. The integration build should also start passing `TICKTOCK_PIEENGINE_QML_DIR` (or build the engine first), so this project's renderer and e2e tests run there.
- **tick-tock-shell (standing rules):** the host layer now also needs libtaskmanager (plasma-workspace), KF6 Config and wayland-client. Qt's private Gui headers are optional, for the e2e tests only. `CLAUDE.md`'s "Requirements" line is the integration session's to update. CI's `with-plasma` job installs `plasma-workspace` and `wayland` for it.
