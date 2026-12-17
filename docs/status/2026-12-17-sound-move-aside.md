# 2026-12-17: the Timepiece sounds as it moves aside and comes back (round 32)

The maintainer, 2026-12-17 (sounds thread's listening page): the move-aside and come-back sounds (TH-17, 8 December) play on every move the Timepiece makes by itself, folding into the bead for a maximized window included. Until now nothing played them.

## Done
- `Timepiece.qml`: `timepieceDodge` as it goes out of the way (a dodge to another placement, the fold into its bead or into the sliver, an opened bead folding back by itself), `timepieceWake` as it comes back (home, or unfolding). They follow the Timepiece volume in Look and Sound.
- Silent when the person moves it (a drag, a flick, Move to), when they open the bead, on another screen, and behind a fullscreen app (the shell is silent there; it only fades).
- `lastMoveSound` and `moveSounds` for tests.

## How often
The Timepiece's own rules, fed 21 everyday window actions (sounds thread, 2026-12-16): 16 visible moves, so 16 sounds. Glass-dodge is -36 LUFS and glass-wake -32, the quietest of Ember's sounds.

## Tests
`renderer`: `dodgesAWindowAndComesBack` (aside, then back), `beadOverAMaximizedWindow` (the fold sounds, opening the bead does not, folding back by itself does).
