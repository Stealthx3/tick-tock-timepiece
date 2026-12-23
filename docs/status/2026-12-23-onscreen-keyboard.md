# 2026-12-23 · On-screen keyboard glyph and pie (feat/onscreen-keyboard)

**Status:** ready for review. Missing tools line 13 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22). Batch 5 of the missing tools.

## What it does

- `src/host/onscreenkeyboard.{h,cpp}`: KWin's `/VirtualKeyboard` (`org.kde.kwin.VirtualKeyboard`), which Plasma's On-Screen Keyboard applet turns, and KWin's tablet mode (`/org/kde/KWin`, `org.kde.KWin.TabletModeManager`).
- **Glyph** `keyboard` (`tt-keyboard`): shows while an on-screen keyboard is set up and KWin is in tablet mode, or while the keyboard is up. It is offered in Always show, because a Steam Deck's trackpads are mice, so KWin is not in tablet mode there. Always show is how a Deck keeps the glyph.
- **Pie:**
  - Show keyboard, or Hide keyboard while it is up. Show works as Plasma's applet's click does: in a text field that takes an input method it activates there, else it forces a plain keyboard.
  - When it comes by itself (a radio group): Never by itself, With touch, Always (KWin's three modes).
  - On-screen keyboard settings… (`kcm_virtualkeyboard`).
- Wording is PLACEHOLDER.

## Tests

- `host.onscreen-keyboard`, against a stand-in for KWin on a private bus: unavailable without KWin; tablet mode; show in a text field; hide; a plain keyboard for an app without an input method; the mode; leaving tablet mode; KWin gone.
- `renderer.timepiece` `onScreenKeyboardGlyph`: the glyph in tablet mode and while up; the pie's slices and checked mode; show, hide, mode. `statusSourcesShow` now expects the keyboard in Always show. It saves the picture.
- `renderer.timepiece` (all of it), e2e `show` and `statuspie` pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

## Open points

- A hand check on the Steam Deck when it arrives (or the Fedora lab VM with a touch device): the keyboard KWin offers there (Maliit or Plasma Keyboard), and whether tablet mode ever turns on.
- No new icons needed (`tt-keyboard`, `tt-hide`).
