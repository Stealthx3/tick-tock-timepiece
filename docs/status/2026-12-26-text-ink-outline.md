# Text ink measured by the glyph outlines (2026-12-26, branch `fix/text-ink-outline`)

Fixes `textInsideThePlate` on Ubuntu 26.04 and 26.10 in the round 46 integration build (tick-tock-shell#164). Tests only: nothing on the plate changes.

## Done

- **Cause:** the test measured each text's ink with `QFontMetricsF::tightBoundingRect`, which rounds every glyph's box out to whole pixels. At zoom 0.5 the digital time is 4 or 5 px tall, and the rounding adds up to 2 px to its width and height (Sora Light's "00:00" at 5 px: 17 x 6 against an outline of 15.2 x 3.8). The measured box crossed the margin by 0.1 px; the outline stays 1.5 to 1.6 px inside it.
- **Why only Ubuntu:** the shell's CI installs `fonts-sora` there, so the digital time is in Sora Light (`clockFit` 0.9). Arch has no Sora, and the time falls back to the system font (Inter). This project's own CI is Arch only, so the Sora path first ran in the integration build.
- **Fix:** `inkOf()` in `tests/renderer_test.cpp` returns the bounds of the unhinted glyph outlines, which is what the distance-field text draws. `textInsideThePlate` and the frame checks (`frameProblems`) use it.
- **Still strict:** with the time drawn at 130 % the test fails with up to 4 px past the margin at zoom 1.

## Open points

None.

## Interface needs

None.
