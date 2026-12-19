# 2026-12-18: a slide round a reel's letters keeps the pointer (round 37)

The maintainer, 2026-12-18: sliding round the A to Z reel's inner ring must not interfere with anything else until the release.

- The Timepiece's own click rules lie over the input layer while a pie is open: a click on the clock or the band closes or switches the pie, and a right press on a tray app's slice opens its menu. During a slide (the controls' new `ownsPointer`) they step aside, so a second finger on the clock or another button does nothing.
- Test: `renderer.timepiece`, `aReelSlideKeepsThePointer` (the Move reel; skipped with controls from before `ownsPointer`).

Needs tick-tock-controls `feat/reel-slide-at-once` and tick-tock-input `feat/controller-owns-pointer` to have an effect; the order of merging does not matter.
