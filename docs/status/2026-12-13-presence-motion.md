# Presence transitions: audited, each with its own motion, none from a stale spot (2026-12-13, branch `fix/presence-motion`)

## Done

The maintainer, testing 0.1.0~20261213 on the workstation (a 1.25 ultrawide beside a 1.0 screen): "Some of the Dodge animations are currently missing or render from weird places. Ensure this is audited and fill the gaps."

### How The Timepiece moves

Everything drawn follows one pose: the clock's spot and size, and each part's rectangle relative to the clock, plus `unfold` (1 shown, 0 folded into the clock). A change of presence or placement moves the pose from where it is drawn now (`poseNow`) to where it belongs, over one duration and easing (`retarget`). The body fades for behind. The bead's faintness, the sliver's line and the corner turn have animations of their own. Durations are the motion studies' (motion-guesses.md in tick-tock-shell, authored values shown at double, as the code keeps them), times the effects speed (`motionScale`, 0 for reduced motion: every transition below becomes immediate).

### The audit

Rules 4.17 to 4.23 (artbook ch. 4), against the motion studies "Dodge", "Bead", "Opening the bead" and "Sliver, then behind". The plates ct-dodge, ct-bead, ct-sliver and ct-behind are stills; their motion is the studies'. Before: main at the time of the audit. After: this PR.

| Transition | Rule | What animates | From → to | Study (shown) | Before | After |
|---|---|---|---|---|---|---|
| placed → dodged (another placement) | 4.17 | position along the edge; the layout of where it lands | drawn spot → new placement | 300 (600) ms | 600 ms slide | same |
| dodged → turning a corner onto a side edge | 4.17 | slide to the corner, then the pills turn 90° about the clock | drawn spot → corner → side | 340 (680) ms turn | slide, then turn 680 | same |
| any → back home (default free) | 4.18 | position | drawn spot → bottom center | 640 (1280) ms | 1280 | same |
| placed → bead (no room) | 4.18, 4.22 | parts fold into the clock and fade; clock to 75 %; position | drawn spot → bead spot | 160 (320) ms | **600** (the slide's duration) | **320** (beadMs) |
| bead → open bead (click) | 4.18 | clock grows from 75 %, parts unfold, in place (turned on a side edge) | bead spot → same spot | 300 (600) ms | 600 (slide; `beadOpenMs` declared, unused) | 600 (beadOpenMs) |
| open bead → bead (left alone) | 4.18 | fold, as into the bead | open spot → bead spot | 380 (760) ms | 600 | **760** (foldMs) |
| bead dragged, released | 4.18, 4.23 | settle onto the edge; a flick slows evenly | drop point → edge | 160 (320) ms; flick its own | beadMs / flick | same |
| placed → sliver (maximized window playing media) | 4.19 | parts fold into the clock; the line comes in as they fade; the clock fades | drawn spot → the line on its edge | 200 (400) ms | **600** (`sliverMs` declared, unused) | **400** (sliverMs) |
| sliver → revealed / back | 4.19 | unfold from the line | the line → its spot | 200 (400) ms | 600 | **400** |
| any → behind (fullscreen) | 4.20 | the whole body fades out; the host unmaps once it is out | in place | none in the studies | fade foldMs (320), PLACEHOLDER | same; **moves while behind are not animated** |
| behind → back | 4.20 | the body fades in | where it belongs **now** | none | fade in, **sliding from the spot it had before going behind** (a dodge or placement change made while unseen played out as it appeared): one of "the weird places" | fades in at its new spot, unfolding there; no slide |
| a surface made anew on another output (PR 150, 151) | 4.8, TP-18 | the whole body fades in | the new output's spot | none | appeared at once with no entrance; a move pending from the old surface could play across | **a defined entrance**: pose snaps to the new spot, body fades in (entranceMs 320 shown, PLACEHOLDER) |
| a new screen size (resolution, scale) | 4.8 | none: a new screen size is not a move | | | snap | same |
| a fan opening (home, Timepiece pie, status, a tray app) while a move is on its way | 4.2, 4.13–4.15 | the fan radiates from the clock or band | the drawn clock or band | | the fan opened at the destination while the clock was still drawn elsewhere: another "weird place" | the move ends first, so the fan and the clock agree |
| a fan from the open bead, a dodged spot, a corner | 4.2 | the fan from where The Timepiece is drawn | | | right once settled | same |
| icons come or go; zoom | 4.8, 1.15 | bands take their length at once | | | at once | same |

Logical versus device pixels at 1.25: the pose is all in logical pixels, in the surface's own coordinates. Nothing mixes in device pixels or another output's coordinates, except the stale cases above, which came from a pose kept across an unseen move or a new surface.

### The fixes

- `presenceMs(from, to)` gives each transition its studied duration (table). `retarget` now knows the presence it moved from.
- Behind: no move is animated while behind. Coming back, the clock's start is where it now belongs, so it unfolds and fades in there.
- `enterSurface()`: the host calls it when `bindToScreen` made the surface anew (`bindToScreen` now reports it). The pose snaps to the new spot and the body fades in from 0 (`entrance`).
- `openFan`: a move still on its way is completed first.
- D-Bus for tests: `Frame` ("clock centre x,y,width,height | body opacity | unfold", as drawn now) and `Morphing`.
- **The move, published** (notifications#72, so its pills follow in lockstep and drop their polling): `MoveMs` is the duration of the move in progress or just started, with the effects speed applied (0 when it applies at once). `MoveEasing` is "InOutCubic", or "OutQuad" for a flicked bead. Both are set as the move starts, from the same values that drive it (`presenceMs`), so they cannot drift from what is drawn. `Presence`, `Placement`, `MoveMs` and `MoveEasing` are announced with `org.freedesktop.DBus.Properties.PropertiesChanged` on `/Timepiece` when they change. At standard speed the values are: fold into the bead 320, open bead refolding 760, opening the bead 600, sliver 400, dodge 600, back home 1280.

### Tests

- New e2e `motion` (and `motion-scaled` at 1.25, 1280x800 logical), at twice the standard durations (`--motion 2`), sampling `Frame` as fast as D-Bus answers through each transition. It drives: a dodge, back home, into the bead, opening it with a click, its refold (`--rebead-ms 1500`), back home from the bead, into behind and back (with a window taking the spot while unseen), into the sliver from shown, and from the sliver to the bead.
  - For each move: it animates (four or more distinct frames), its first frame is where The Timepiece was drawn before (within 6 px), and its last is ClockRect (within 2 px).
  - For each fold and fade: values pass between 0 and 1 and end at the target.
  - Back from behind: no frame with any opacity is away from the new spot, and the placement is the dodged one.
- e2e `screens` (two outputs at 1 and 1.25) now runs at `--motion 2` and samples the move to the new primary: the body fades in, and no visible frame is away from the target.
- e2e `motion` also checks what is published: `MoveMs` 1200 after a dodge and 640 into the bead (at `--motion 2`), `MoveEasing` InOutCubic, and PropertiesChanged announcing `MoveMs` and `Presence`.

- Also: `SetNow` (tests) now sets a `nowOverride` the clock face prefers, rather than `now`, which the host binds to Plasma's clock. A minute turning over during `handaa` put the hands back at the real time, failing it once in the full suite.

## Open points

- Behind's fade and the new surface's entrance have no timing in the motion studies: PLACEHOLDERs (320 ms shown), for the studies.
- The corner turn, the bead's settle and the flick were already as studied and are unchanged.

## Interface needs

- New on `org.ticktock.Timepiece` (for tick-tock-notifications, notifications#72): `MoveMs`, `MoveEasing`, and PropertiesChanged for `Presence`, `Placement`, `MoveMs` and `MoveEasing`.
