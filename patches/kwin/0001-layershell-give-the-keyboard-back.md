# Merge request text: layershell: hand activation on when a layer surface gives up the keyboard

Ready to file on invent.kde.org against `plasma/kwin` (`master`). Patch: `0001-layershell-give-the-keyboard-back.patch`.

**Status:** see `patches/README.md`.

---

**Bug report (for bugs.kde.org, component kwin / wayland-generic):**

**Title:** Keyboard focus stays on a layer-shell surface after it sets keyboard_interactivity to none

**Steps:**

1. Focus an ordinary window (for example a text editor).
2. A client maps a `zwlr_layer_surface_v1` on the top or overlay layer and sets `keyboard_interactivity` to exclusive (1). KWin activates it, and it gets the keyboard.
3. The client sets `keyboard_interactivity` back to none (0) and commits, keeping the surface mapped. This is what a shell does with a persistent panel-like surface that takes the keyboard only while one of its menus is open.
4. Type.

**Expected:** the keyboard goes back to the window from step 1, as it does when the layer surface is unmapped.

**Actual:** KWin sends no `wl_keyboard.leave` to the layer surface, and the editor gets no keys. The layer surface stays KWin's active window until something else is activated, for example by clicking.

**Where:** `LayerShellV1Window::handleAcceptsFocusChanged()` activates a top or overlay layer surface when it starts accepting focus, but does nothing when it stops. Unmapping goes through window teardown, which activates the next window.

Seen with KWin 6.8.3 (Arch) and 6.6.7 (Ubuntu 26.04) in a nested `kwin_wayland --virtual`; a client trace (`WAYLAND_DEBUG`) shows `set_keyboard_interactivity(0)` and no `wl_keyboard.leave` afterwards.

---

**Merge request title:** layershell: hand activation on when a layer surface gives up the keyboard

**Description:**

A top or overlay layer surface that sets `keyboard_interactivity` to none while staying mapped keeps KWin's activation, and with it the keyboard, until something else is activated. Keys typed next go nowhere.

KWin activates such a surface when it starts accepting focus (`handleAcceptsFocusChanged`). This change does the reverse when it stops accepting focus while it is the active window: `workspace()->activateNextWindow(this)`. That is what happens when the surface is unmapped, and what `XdgToplevelWindow::doMinimize()` does for a minimized window.

Shells that keep one mapped layer surface and take the keyboard only while a menu is open can then give typing back to the application by dropping their interactivity, without unmapping.

**Testing:** `autotests/integration/layershellv1window_test.cpp`, new `testDeactivateGivesFocusBack`. An xdg toplevel is active; a top-layer surface with exclusive interactivity takes activation; after it sets interactivity to none and commits, the layer window is no longer active and the toplevel is active again. Run with `patches/kwin/build-and-test.sh`.

---

Context for Tick-Tock (not part of the MR text): The Timepiece took the keyboard on its own, always-mapped layer surface for its pies, and typing did not come back to the app when a pie closed. It now uses a separate key surface that it unmaps instead (`KeyCatcher` in `src/host/main.cpp`), so it does not depend on this change. See `docs/status.md`, "The keyboard comes back to the app".
