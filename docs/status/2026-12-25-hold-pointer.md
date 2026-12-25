# The e2e session keeps one fake input device (2026-12-25, branch `test/hold-pointer`)

tick-tock-table#141 and tick-tock-home-search#130 fixed two flakes with one cause: the nested KWin has no input device of its own. Each fake-input call adds a fake device (pointer, keyboard and touch) and removes it about 100 ms after its last event, so the seat gains and loses its pointer with every call. Qt then destroys and makes again its `wl_pointer` each time. It may drop an event it has not handed on yet (#141), and KWin sends the new pointer an old enter serial (#130).

- **Change (test only):** `tests/e2e/session.sh` starts one fake-input `sleep 600000` before any case starts its programs, as a computer keeps its mouse, and kills it when the session ends. Every `e2e.*` case then keeps one device; no case needed another change.
- **Runs:** the whole-shell build (tick-tock-shell main, each component at its main with this branch), in the shell CI's Ubuntu 26.04 and 26.10 images, all 46 timepiece e2e tests per run. Per image: 3 unlimited runs and 1 held to two CPUs. All 8 runs pass (per image 3 of 3 unlimited and 1 of 1 on two CPUs), with up to ten other e2e containers running beside them. No fake-input process was left after the sessions.
- **Users:** not affected; a real seat keeps its mouse.

Open points: none. Interface needs: none.
