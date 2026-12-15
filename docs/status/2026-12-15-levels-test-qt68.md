# levelScrollExact loads on Qt 6.8 (2026-12-15, branch `fix/levels-test-qt68`)

## Done

- Pins round 29 (shell#112) failed on the Debian 13 leg (Qt 6.8.2) in the renderer test `levelScrollExact` (PR 157): "Type Level unavailable", then "levels_test.qml: No such file or directory".
- Cause: the test declared its fake bindings as inline components (`component Level: QtObject`) in QML given with `setData`. Qt 6.8 looks an inline type up by loading the document's URL, and there is no such file. Newer Qt versions do not.
- The test now makes each fake binding as a plain object, with or without `requestExact`. What it checks is unchanged. It was the only use of inline components in this project's tests and QML, so the product code was not affected.

## Open points

- None.

## Interface needs

- None.
