# The bands' outer ends are round (2026-12-12, branch `fix/round-band-ends`)

Release 1 blocker from the maintainer's workstation test of the pins round 25 .deb: "Please round out the band edges, the angled edges are not intended."

- The outer bands' angled end (a chamfer 0.8 of the thickness long to a blunt nose, after the plates) is now a round end: a semicircle the band's thickness across, like the core pill's. This is the maintainer's decision, which replaces the artbook reading (rules 4.6, 4.7; the plates).
- It is drawn the same way as before (TP-01): the fill on whole-pixel bounds, and the 1 px rim as its own stroke inset half a pixel, both on the curve renderer. The ticks stop short of the round end.
- The shape is The Timepiece's own (`Timepiece.qml`, `bandPill`), not tick-tock-themes'.
- Tests: e2e `bandedges` measures the end in nested snapshots at 1366x768, at five placements (now with the corner `bottom-right`) and three zooms:
  - `round-end`: each row's covered length is the semicircle's, within 0.6 px;
  - `round-aa`: the curve is anti-aliased;
  - the straight edges are whole pixels, and the ticks are even.

  These replace the chamfer and nose checks. Negative control: on the snapshots of the angled end, `round-end` fails at every zoom.
- Screenshots: `docs/frames/round-band-ends.png` (bottom-center, the bottom-right corner, the left edge, top-center).

## Open points

- The artbook's plates still draw the angled end: for the artbook owner, to redraw or note the decision.
