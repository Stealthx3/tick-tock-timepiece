# The status icons and the core's buttons light up and name themselves (2026-12-18, branch `feat/system-item-hints`)

The maintainer's request of 2026-12-18 (round 35): the highlight that tray apps' icons have on hover, for the status icons The Timepiece draws itself (network/Wi-Fi, battery, volume, microphone, Bluetooth, VPN) and for the core's two buttons (notification recall, window overview).

## Done

| What | On hover | On a press |
|---|---|---|
| A status icon | The tray apps' amber outline, in and out over 240 ms. After 600 ms a plate on the screen side names it, its state as its pie's hub says it, and what a click does: "Wi-Fi · Home · click opens its pie", "Battery · 81% · click opens its pie". | The plate goes at once, with no fade; hovered again, it comes back after its wait. |
| Notification recall | The same outline; "Notifications · 2 waiting · click shows them" ("none waiting"). | The same. |
| Window overview | The same outline (it keeps its amber ring while the overview is open); "Window overview · click shows every window", or "not available" without an overview. | The same. |

- **One look, one motion:** the outline is the tray apps' (now `HoverOutline.qml`, used by every icon and both buttons), and the plate is the clock's (now `HoverHint.qml`, used by the clock too): the same wait (600 ms), fade (240 ms, following the Timepiece's own speed; at once with effects off), place on the screen side, and the round 33 rule that a press puts it away at once.
- **Drawn over everything:** the icons' and buttons' plates are drawn in a layer of their own over the bands, the core and the clock, so no pill covers them.
- **Not while** a pie is open, The Timepiece is folded or something is being dragged, as the clock's.
- The wording is a PLACEHOLDER.

## Checked

- Renderer, new: `systemItemsLightAndNameThemselves`: each status icon and both buttons light up and show their plate on hover, with their words, on the screen side; a press puts the plate away at once; it comes back fading in on the next hover. It fails on main.
- Renderer, unchanged and still passing: `hintGoesAtOnceOnClick` and `clockRingAndHintFade` (the clock's plate, now the shared one).

## Open points

- **A tray app's icon** has the outline but no plate. The maintainer's request names "a highlight hint like app tray icons have": the plates here go further. Either tray apps get a plate too (their title, "click opens it, right-click for its menu"), or the plates here go and only the outline stays.
- The wording, and whether the volume and microphone plates should say that the wheel sets them.

## Interface needs

- None.
