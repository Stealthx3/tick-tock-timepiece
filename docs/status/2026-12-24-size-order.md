# 2026-12-24 · Size, smallest first (fix/size-order)

**Status:** ready for review. The maintainer (2026-12-24): Size's options keep size order, Small, Theme size, Large, Larger.

## What changed

- Size inside Move lists `sizeOrder` (Small, Theme size, Large, Larger). They had come A to Z (Large, Larger, Small, Theme size) since Size was added. The cause was in the Timepiece, not the engine: a `var` property holds `sizeFactors` as a map, and its keys come out sorted. The engine keeps a pie's slices in the menu's order and sorts only reels (A to Z, rule 2.15), so no mark in the menu format is needed.

## Tests

- `renderer.timepiece` `trayPie`: Move, Size gives "Small|Theme size|Large|Larger".
