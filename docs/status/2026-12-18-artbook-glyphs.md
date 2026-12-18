# The status pie draws the artbook's glyphs (2026-12-18, branch `feat/artbook-glyphs`)

Artbook edition 5.17 (p. 19, "Status and tray") draws Night light; tick-tock-themes now has it (`tt-nightlight`, its `docs/icons.md`).

- **Night light** is `tt-nightlight`, on or off (the switch dims it), in the status pie and its descriptor; it was Breeze's `redshift-status-on`/`-off`.
- **Wi-Fi switched off** is the band's own offline glyph, `tt-offline`, not Breeze's `network-wireless-disconnected`.
- **Test:** `renderer` status pie: every status slice's icon is a `tt-` glyph, Night light's `tt-nightlight`.

## Open points

The band's wired-network icon is still Breeze's `network-wired`: the artbook draws no wired glyph (tick-tock-themes' `tt-wired` is a placeholder).

## Interface needs

tick-tock-themes' artbook glyphs pull request first (`tt-nightlight`).
