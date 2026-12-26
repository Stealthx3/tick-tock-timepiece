# Digital faces in Sora Light; the hotspot password in the fixed-width font (2026-12-26, branch `feat/font-plates`)

Ember's font set (artbook 5.20 pp. 33-34, 56; tick-tock-themes `docs/fonts.md`), approved by the maintainer on 2026-12-26.

## Done

- **Digital faces:** the time of the digital and wide digital faces is in Sora Light where Sora is installed (the maintainer's answer to Q3: "Light"). The lock screen's large time stays ExtraLight.
  - It is picked by style name, because fonts-sora's weights are wrong.
  - The face's other text follows Plasma's general font (Figtree in Ember).
- **Fit:** Sora's figures are wider than Inter's, so the time is drawn 10 % smaller (`clockFit`, through `FitText.fitScale`). That keeps its ink inside the round plate (`textInsideThePlate`). The scale applies after the width fit too, so it also holds where the width decides the size.
- **Hotspot password:** in Plasma's fixed-width font (`SystemFonts.fixed`, org.ticktock.themes; Ember: IBM Plex Mono), not fontconfig's "monospace".
- **Test helper:** `keyFramesOfTheFaces` saves the faces at rest when `TICKTOCK_TIMEPIECE_SNAPSHOT_DIR` is set (pictures for reviews), and is skipped otherwise.

## Open points

None.

## Interface needs

- Needs tick-tock-themes with `SystemFonts` (the font-plates PR there).
