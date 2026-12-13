# Scroll over the volume glyph to change the volume (2026-12-13, branch `feat/volume-scroll`)

## Done

- The maintainer, 2026-12-13: "I should be able to scroll while hovering over the volume tray icon and change the volume that way."
- A wheel or touchpad scroll over the band's volume glyph steps the default output's volume, as Plasma's volume applet does:
  - **Step:** one per notch, of Plasma's `VolumeStep` (`plasmaparc`, `[General]`; 5 % by default), taken in whole steps of the binding's own grid. The host reads it and follows changes live.
  - **Touchpad:** small `angleDelta`s add up to a notch (120) before a step, so a touchpad does not jump.
  - **Limits:** clamped at 0 and 100 %, or 150 % with Plasma's `RaiseMaximumVolume`. Scrolling down from a volume raised above that elsewhere is allowed.
  - **Backend:** the existing `output-volume` binding (tick-tock-controls' OutputVolume, WirePlumber).
- A middle click on the glyph mutes or unmutes, as Plasma's does.
- **Feedback:** the new value shows on a small plate beside the glyph for a moment (PLACEHOLDER look and duration), and the theme's `detent` sound plays, the volume dial's step tick (FeedbackSounds, at the Controls volume).
- Test: renderer `volumeScroll`, with real wheel events on the glyph. It checks a notch up and two down (6 %, the default 5 % on the 2 % grid), the value plate, touchpad deltas adding up, a step of 10, clamping at 100 % and at 0, 150 % with the raised maximum, and middle-click mute and unmute without opening a pie.

## Open points

- **5 % steps:** the volume binding keeps values on a 2 % grid (rule 2.10's dial tick) and snaps every request to it. Plasma's 5 % would walk 50, 56, 60, 66, so the step is taken as the nearest whole number of grid steps: 5 % is 6 %, while 4 % and 10 % are exact. Exact 5 % steps need tick-tock-controls to accept off-grid requests, or a 1 % grid.

- **150 %:** tick-tock-controls' OutputVolume binding still reports a maximum of 100 % unless the volume was raised above it elsewhere (its own PLACEHOLDER), and it clamps requests to that. So with Plasma's raised maximum, scrolling stops at 100 % until that binding offers 150 %. That change belongs to tick-tock-controls.
- **Microphone:** not done. There is no input-volume binding (tick-tock-controls has only OutputVolume), so scrolling over the microphone glyph would need one there first.
- **Plate look:** the value plate's look and duration are placeholders for the artbook.

## Interface needs

- tick-tock-controls: an input-volume binding, and OutputVolume honouring Plasma's RaiseMaximumVolume (both optional, for the open points above).
