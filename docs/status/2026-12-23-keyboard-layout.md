# 2026-12-23 · Keyboard layout glyph and pie (feat/keyboard-layout)

**Status:** ready for review. Missing tools line 5 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22). Batch 3 of the missing tools.

## What it does

- `src/host/keyboardlayouts.{h,cpp}`: KWin's `org.kde.keyboard` `/Layouts` (`org.kde.KeyboardLayouts`), the service Plasma's keyboard layout applet reads. It gives the layouts in KWin's order, the one in use, `setLayout()`, `next()`, and follows `layoutChanged` and `layoutListChanged`.
- **Glyph** `layout`, after VPN: it shows while more than one layout is set, as Plasma's applet does. It is the layout's code as text (its display name when one is set, else its short name, "us"), since the band draws a glyph's text where there is no icon. Not offered in Always show.
- **Pie:** each layout by its long name with its code as the second line. The one in use is checked (a radio group), then Keyboard settings… (`kcm_keyboard`). Choosing one switches to it. More than seven layouts become a reel (rule 2.21).
- Wording is PLACEHOLDER.

## Tests

- `host.keyboard-layouts`, against a stand-in for KWin's service on a private bus: unavailable without it; the list and codes (a display name wins); choosing one; switching elsewhere; a layout added; KWin gone.
- `renderer.timepiece` `keyboardLayoutGlyph`: no glyph with one layout; the code as the glyph; the pie's slices and the checked one; choosing one. It saves the pictures.
- Both pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

## Open points

- Not built: scrolling over the glyph to step through layouts, as Plasma's applet does; a flag instead of the code (Plasma offers it as an option).
- No new icons needed (the glyph is text; slices use `tt-keyboard`).
