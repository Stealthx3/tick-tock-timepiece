# The Timepiece reads Plasma's animation speed (2026-12-25, branch `feat/plasma-animation-speed`)

Settings fold, phase 3, section 1: the global animation speed is shared with the plain Plasma session. Plumbing only; nothing visible changes.

- **What was done:** `src/host/animationspeed.{h,cpp}` holds the all-effects rule (the speed names' mapping moved there from `main.cpp`). The Timepiece's speed is now: `--motion` if given; else `[Timepiece] TimepieceSpeed` when it names a known step; else the all-effects factor: `kdeglobals` `[KDE] AnimationDurationFactor` when set (negative reads as 0), else `[Animation] AllEffects` in `ticktockrc` when it is a known step and `[Animation] MovedToPlasma` is not `true`, else 1.
- **Live:** `kdeglobals` (group `KDE`) is watched with a second `KConfigWatcher`, next to the existing `ticktockrc` one; `MovedToPlasma` arrives through the `ticktockrc` watcher's `Animation` group, which already re-reads.
- **Read only:** nothing here writes `kdeglobals` or `MovedToPlasma`; `AllEffects` is never deleted. tick-tock-themes does the one-time copy.
- **Behaviour note:** an unknown `TimepieceSpeed` text now falls to the all-effects factor (the spec's rule); before, it meant standard. A known step behaves as before.
- **Tests:** new `tick-tock-timepiece.host.animation-speed` (private `XDG_CONFIG_HOME`): step mapping, nothing set, Plasma's key wins (0 and negative too), `AllEffects` honoured when Plasma's key is absent and not moved, ignored after `MovedToPlasma=true`, per-effect key wins, live change of `kdeglobals` through the same watcher (skips if there is no session bus). The e2e speed cases are unchanged (comments only).
- **Comments:** `Timepiece.qml` and `tests/e2e/session.sh` describe the new order.

Next: the other components (pies, controls) take the same rule; tick-tock-themes writes the one-time copy and the marker.

Open points: the pies' and controls' own speeds (`AnimationSpeed` in tick-tock-controls, the pie engine) still follow `AllEffects` only until their own phase-3 changes land, so the three can differ for a user who set Plasma's slider and never had `AllEffects`. Interface needs: none.
