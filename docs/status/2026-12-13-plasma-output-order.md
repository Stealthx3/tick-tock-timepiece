# The Timepiece on Plasma's primary output (2026-12-13, branch `fix/plasma-output-order`)

## Done

- Follow-up to the fractional-scale work (PR 150): The Timepiece went on Qt's primary screen, which on Wayland is only the first output KWin announces, not Plasma's primary. On the maintainer's workstation Plasma's order is DP-2 (the 1.25 ultrawide), then DP-3.
- `OutputOrder` (`src/host/outputorder.h`) reads Plasma's order of outputs, through the protocol plasmashell places its panels by (`kde_output_order_v1`, plasma-wayland-protocols). The Timepiece, the tray peek and the key surface go on the first output in that order that Qt knows, else on Qt's primary screen (with no such protocol, as before). The first list is waited for (a few Wayland round trips) before the first surface is made, so they start on the right output. When the order changes, an output is added or removed, or a geometry changes, every surface moves to the new first output, made again there at its ratio (PR 150's `bindToScreen`).
- The desktop file lists `kde_output_order_v1` among its Wayland interfaces: KWin hands it only to programs that ask for it there, as plasmashell does.
- Logged: `Plasma's output order: DP-2, DP-3`, each time it changes.
- Test: `screens` now starts with Plasma's primary on the output that is not Qt's first (the scale 1 one). The Timepiece starts there at ratio 1, follows a new primary to the 1.25 output at 1.25 (a pie opens there), moves to the scale 1 output when the primary's output goes, and comes back at 1.25 when it returns as primary.

## Open points

- The e2e run KWin without its permission checks, so they do not check the desktop file's interface list; on the workstation, the log line shows whether the order arrived.

## Interface needs

- None. New build dependency: Qt 6's WaylandClient module (for the generated protocol code), which every supported Plasma ships.
