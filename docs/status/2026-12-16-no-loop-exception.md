# No binding loop is excused any more (2026-12-16, branch `test/no-loop-exception`)

## Done

- tick-tock-themes#155 fixed the loop in `ThemedLook.qml` (the levels folding away). The exception for it in the renderer test and in `run-e2e.sh` is gone: any binding loop, whoever's, fails the test it shows in.

## Open points

- The tests now need tick-tock-themes with #155 in it.

## Interface needs

- None.
