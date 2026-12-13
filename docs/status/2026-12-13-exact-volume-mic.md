# Exact volume steps, and the microphone glyph scrolls (2026-12-13, branch `feat/exact-volume-mic`)

## Done

- Follow-up to PR 155, using what controls#81 added: `ValueBinding.requestExact` (a request kept to the range, off the 2 % grid), OutputVolume up to 150 % with Plasma's raised maximum, and an `InputVolume` binding (`input-volume`, its switch `input-mute`) for the default source.
- **Exact steps:** scrolling over the volume glyph now steps in Plasma's exact `VolumeStep` (5 % stays 5 %) where the binding has `requestExact`. With an older tick-tock-controls it keeps PR 155's whole grid steps (5 % as 6 %).
- **Microphone:** the host loads InputVolume beside OutputVolume. Scrolling over the microphone glyph turns the input volume, and a middle click mutes it, with the value on the same plate as the volume's. With an older tick-tock-controls (no InputVolume), the microphone glyph does not scroll, and its middle click falls back to the host's own `input-mute` switch.
- Each glyph keeps its own wheel accumulator, so a touchpad's partial notch on one never moves the other.
- Tests:
  - `volumeScroll`: expects exact or grid steps by whether the binding offers `requestExact`, so it holds with either tick-tock-controls.
  - The new `levelScrollExact`, with fake bindings shaped like controls#81's: exact 5 % steps; the microphone turning the input volume with its value shown; a middle click muting the microphone but not the output; and with a binding lacking `requestExact` and no input volume, grid steps and a microphone glyph that does not scroll.

## Open points

- None.

## Interface needs

- None (uses controls#81's `requestExact` and `InputVolume`, both guarded).
