# The clock's hand aims the slice under the pointer (2026-12-13, branch `fix/aim-by-slice-index`)

## Done

- From the maintainer's workstation: the Timepiece seemed to aim at the slices' old places, from before they were reordered.
- Cause: `pie.aimedIndex` is the aimed item's index, while a level's `slices` are in the drawn order. The clock's aim hand (`clock.aimAngle`) and `aimedSliceId()` (the status pie's hold on Wi-Fi, Bluetooth and Night light) read `slices[aimedIndex]`, the slice drawn in the aimed item's old place. They differ as soon as a menu carries its own fan or corner order (the engine's `slotOrder()`), as tick-tock-home's arranged home pie does, or a person arranges a pie.
- Fix: `aimedSlice()` finds the slice by its `index`. The hand, `aimedSliceId()` and `trayItemAimed()` all use it. The engine's hit test is unchanged: the aimed slice was always the one under the pointer; only the hand and the hold pointed elsewhere.
- Tests: the new e2e `aim` sets a home menu with its own fan and corner orders, then at six placements (both tick sides, both sides, two corners) opens the home fan, the Timepiece pie and the status pie. For each, it moves the pointer to the middle of each drawn slice (SlicePoint) and checks that this slice is aimed (a dimmed slice aims nothing, as the engine rules) and, in the home fan, that the hand points at its drawn centre. It also checks that the drawn order differed from the items' order somewhere. `aim-scaled` runs the same at scale 1.25 (1708x960, 1366x768 logical). New D-Bus test hooks: `Aim`, `SliceOrder`, `DimmedSlices`, `SetHomeMenu`.

## Open points

- None.

## Interface needs

- None.
