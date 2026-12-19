# The clock's icons follow the real level (2026-12-18, branch `feat/icon-picks`)

The maintainer's choice from the icon audit's contact sheet.

## Done

- **Wi-Fi, volume and battery** have a picture per level, in the band and in their pies; each network in the Wi-Fi pie shows its own strength. The steps are the icon theme's (tick-tock-themes' `docs/icons.md`). Plasma's own low-battery level still wins, and volume at 0 is the muted speaker.
- **`NetworkStatus.wifiStrength`** (new, -1 when unknown) follows the connected access point by its own signals, also when roaming. A new strength reads nothing again and has its own signal.
- **The Timepiece pie**: Move, Size and Always show draw the artbook's glyphs (edition 5.17, p. 19); so does Tray apps in the status pie.
- **Headphones** as an audio output have their glyph, told from PipeWire's form factor, icon or ALSA name, never from the label.

## Checked

- `renderer_test`: the glyph for each reading. `statussources_test`: the strength is read, followed without another read, changes with the access point and goes away. `tray_test`: headphones.

## Interface needs

- tick-tock-themes' `feat/icon-picks` first (the level glyphs).
