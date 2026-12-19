# Power profiles and a wired connection wear their own glyphs (2026-12-18, branch `fix/icon-audit`)

Found by the icon audit, in the running clock.

## Done

- **The battery's pie:** Performance was drawn with Shut down's glyph (`tt-power`) and Balanced with the battery's own. Both have had glyphs in tick-tock-themes for a while (`tt-performance`, `tt-balanced`); the stand-ins are gone.
- **The network icon on a wired connection** was Breeze's `network-wired` among Ember's glyphs; it is `tt-wired`.

## Checked

- `renderer_test`: the three profiles name exactly their own glyphs (it only counted that they differ before), and the wired icon is Ember's.

## Open points

- All three glyphs are Ember's placeholders, not in the artbook. They are on the icon audit's contact sheet for the maintainer.

## Interface needs

- None: tick-tock-themes already has the three glyphs.
