# Show keyboard with the pointer on The Timepiece (2026-12-31, branch `fix/keyboard-show-wait`)

A follow-up to `2026-12-31-keyboard-pie-show.md`. In tick-tock-context-pies the same kind of wait turned out to end only by its limit (tick-tock-context-pies#166), so the wait here was measured. It is right, but with the pointer resting on The Timepiece, Show often brought nothing up.

- **The wait** (`afterKeyboardLeft()`, limit 3 s) never ran to its limit. KWin was asked 2 to 37 ms after the choice, at standard and at half animation speed, on KWin 6.6 and 6.8.
  - The key catcher is unmapped as the pie closes, about 1 ms after the choice, not after the close motion. KWin gives the app the keyboard within the next few ms, and Qt then says that the focus left. With KWin stopped for 300 ms at that moment, Qt said so only after KWin had gone on and moved the keyboard. So it needs no `wl_display.sync`, unlike the context pies, whose surface keeps the keyboard through its close motion.
- **The fault:** with the pointer on the clock or a status band as the pie closes, or moving onto one right after, the hover took the keyboard back 2 to 55 ms after the choice. KWin drops a show request when the focus moves on (`InputMethod::setTrackedWindow()`). In 3 of 10 choices with the pointer on the clock (KWin 6.6), the catcher even had the keyboard again as KWin was asked. The panel then stayed away, also once the pointer had left.
- **Fix** (`Timepiece.qml`, `runAction`): Show sets `clockKeyboardRevoked`, as any focus loss does: the clock and the bands leave the keyboard alone until the pointer has left them and comes back. The 3 s stay only for the case that nothing ever says the focus left; the clock and the bands can no longer cause it.
- **With the real Plasma Keyboard** (KWin 6.6 as the Tick-Tock session starts it, with `enabled` off before; KWin 6.8; both speeds), the panel came up in:

  | Pointer | Before | After |
  |---|---|---|
  | Away from The Timepiece | 12 of 12 | 12 of 12 |
  | On the clock, on the glyph, or moving onto the clock, KWin 6.6 | 4 of 18 | 18 of 18 |
  | The same, KWin 6.8 | 9 of 18 | 18 of 18 |

- **Test:** the new e2e case `keyboardshow`, on KWin's own `/VirtualKeyboard`, reads from the bus whom KWin gives the focus and when it is asked: the app first, then the request, then no more moves. It covers both speeds, with the pointer away and on the clock. Without the fix it fails for the pointer on the clock, on KWin 6.6 and 6.8. It also checks that the clock takes the keyboard again on the pointer's next visit. (Since `2026-12-31-keyboardshow-order.md` it goes by KWin's own time for the focus, not by the order on the bus.)
- **Runs:** the whole suite once, 78 of 78 on Ubuntu 26.04 (KWin 6.6) and 79 of 79 on Arch (KWin 6.8). `keyboardshow` 10 of 10 in a row on one processor core shared with three busy loops.

Open points:
- After Show with the pointer elsewhere, the clock's zoom keys (Ctrl and the wheel) do not work on the pointer's first visit to The Timepiece, only from the second: the flag is cleared as the pointer leaves.
- KWin 6.7 was not run here (no image for it); the case runs there in the shell's CI.

Interface needs: none.
