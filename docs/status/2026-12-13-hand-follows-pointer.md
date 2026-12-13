# The clock's aim hand follows the pointer (2026-12-13, branch `fix/hand-follows-pointer`)

## Done

- The maintainer, 2026-12-13: "When a clock-launched home pie is triggered, the aim hand from the clock should function the same way the aim in the meta-launched pie does. Following the cursor specifically and not snapping to any slice. We will rely on the slice-highlight animation to indicate the aimed slice specifically." This replaces PR 148's hand, which swung to the aimed slice's centre.
- On a pie opened from the clock, the hand points at the pointer, from the clock's drawn centre, on every move. The clock takes the hub's place on both pies opened from it (rule 4.2), so this covers the home pie and the Timepiece pie (right-click). The pointer comes from the engine's `pointer`, which exists for looks that draw a hand following it. The hand turns with the pointer at once, with no swing, and never snaps to a slice. While the pointer is on the clock face, the hand keeps the time.
- The aimed slice is unchanged: the engine's hit test, under the pointer, shown by its highlight.
- With no pointer aim, when the aim changes without the pointer moving (keys, a stick), the hand points at the aimed slice's centre again.
- A band's fan (the status pie, a tray app's pie) has a hub of its own, and the hand keeps the time there.
- Tests (e2e `aim`, `aim-scaled` at 1.25): at each placement, corner fans included, the pointer goes on each drawn slice's middle and two points off it (new D-Bus `AimPoints`). That slice is aimed (a dimmed one aims nothing), and on the clock's pies the hand is within 2° of the pointer's direction from the clock's centre. An arrow key then points the hand at the aimed slice's centre. On the status fan the hand does not aim. `Aim` now reports the hand with nothing aimed too (`-@-|<hand>`). `aim-scaled` covers three placements (an edge, a side, a corner) to keep within the run's time.

## Open points

- The Timepiece pie (right-click) follows the pointer too, as it also has the clock for a hub; say if it should differ.

## Interface needs

- None.
