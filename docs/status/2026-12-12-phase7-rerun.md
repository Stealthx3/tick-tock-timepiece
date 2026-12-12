# Phase 7, second pass (2026-12-12, branch `chore/phase7-rerun`)

Phase 7 rechecked on main 3e6074e after the audit's fix pass, nested on the Dell against its live build (pie engine 3d948ba). 39 of 39 pass, 22 of them e2e cases.

- **7.6:** `docs/exit-check.md` rerun row by row: every row passes, except row 6 (hand) and row 16 (Plasma 6.6 LTS: not yet, the Dell has the current release only; integration's `ubuntu-plasma` release build is next). No fails, so no code changed.
- **7.1:** e2e `a11y` now also checks:
  - an icon that Always show adds is on the bus with its name, and one it removes is gone (`atspi-surface.py --absent`);
  - the status pie is a named popup menu of named menu items, and so is the Timepiece pie's Notifications ring (Do not disturb, Hide delay).
  
  `docs/accessibility.md` now records the screen reader's press (TP-15, #130), which it still called undone.
- **7.2:** e2e `crash` brings it back in 2.1 s on the same placement, and a click then works. The loop guard keeps the fourth crash down, and no core is left.
- **7.5:** `docs/artbook-walk.md` has a second close-out for the rows the audit touched (band tips, corner fans, sliver, bead, behind, tip, Notifications ring).

## Hand checks for the maintainer's sheet

- A swipe in from the sliver's edge with a finger (a touch screen).
- The tray peek over a fullscreen video.
- The real multi-window desktop (exit-check row 6), including Alt-Tab away from a fullscreen video.
- The overview button with tick-tock-windows.
- The band tips and the clock's shadow on the real GPU.
- The audio steps in the audit's "Audio walk".

## Open points (not blocking, follow-ups)

- **Pie engine, Timepiece pie in a corner:** in the clock's quarter fan (7 slices), the icons are about 8 px, smaller than the submenu chevrons.
- **Pie engine, tray app pie in a corner:** the hub title clips ("Test…"), and the hub disc runs past the screen edge.
- **Pie engine (LW-08):** a submenu's parent node label is cut at the screen edge.
- The clock tip's text is still a placeholder (ct-states).
- The motion for an icon arriving in, or leaving, a band (unchanged).
