# Smooth at fractional scale, on the right output (2026-12-13, branch `fix/fractional-scale-aa`)

## Done

- From the maintainer's workstation (3440x1440 at scale 1.25 beside a screen at 1, NVIDIA): the hour hand and some text were jagged. The Dell and CI had only ever run at scale 1.
- **Reproduced at fractional scale.** `kwin_wayland --virtual --scale` only enlarges the output (the client still draws at 1), so the e2e cases set the output's scale with `kscreen-doctor` (1708x960 at 1.25, 1366x768 logical). There, The Timepiece draws at device pixel ratio 1.25 through wp_fractional_scale_v1, and the hands are anti-aliased (new `handaa-125`, `handaa-15`).
- **Edges on whole device pixels.** At 1.25, a logical pixel is 1.25 device pixels, so the 1 px band rims, the core's border and the band ticks (unantialiased, 1 px wide) landed on changing fractions: ticks one or two pixels wide, rims soft in places. They are now one device pixel. The pill edges, thicknesses, tick steps and positions snap to whole device pixels. Positions use the buffer's own ratio per axis: a 1366 px wide window at 1.25 is a 1708 px buffer, and with exactly 1.25 the right edge drifted half a pixel. The renderer has a new `devicePixelRatio` property, which the host sets from its window; at 1 nothing changes.
- **Surfaces on their output, at its ratio.** The Timepiece, the tray peek and the key surface are bound to their output explicitly (LayerShellQt's `screen`) before they are created. When the screen changes, the surface is destroyed and made again on the new output, its geometry set first (Qt picks a new surface's output from it): `QWindow::setScreen` alone never moves a mapped layer surface on Wayland, and a surface only hidden and shown again kept the old output's fractional scale (1.25 drawn on a scale 1 output, and the reverse). When its output goes away, a surface is kept rather than closed, and is mapped on the next output.
- **Logged:** `The Timepiece on <output> at device pixel ratio <r>` (and the same for the tray peek) each time either changes. D-Bus `DevicePixelRatio` and `SetNow` serve the tests.
- Tests:
  - `bandedges-125`: the band tips, straight edges and ticks at 1.25, in device pixels;
  - `handaa-125` and `handaa-15`: both hands' long edges anti-aliased at zoom 1 and 2 (`timepiece-test-edges --hand`, the clock stopped at 10:08);
  - `screens`: two outputs, at 1 and at 1.25 placed to its right. The Timepiece draws at its output's ratio and logs it; when that output is disabled, it is made again on the other output at that output's ratio, a pie still opens there, and when that one goes in turn it is back on the first at the first ratio (there and back, which catches a reused surface's stale scale, as in home-search#103).

## Open points

- **Which output:** The Timepiece goes on Qt's primary screen, which on Wayland is the first output KWin announces, not Plasma's primary (the kde-output-order-v1 protocol). On a two-screen desk it may start on the other screen. Following Plasma's order is a follow-up, for the integration session to decide.
- Not tried on NVIDIA: the Dell has Intel graphics, and the e2e run on software GL. The workstation's log will now show the output and ratio it draws at.

## Interface needs

- None.
