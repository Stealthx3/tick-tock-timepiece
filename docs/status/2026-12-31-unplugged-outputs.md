# Outputs with nothing plugged in are not offered (2026-12-31, branch `fix/unplugged-outputs`)

On a handheld whose sound card has its speaker and its headphones in one profile, the Volume pie listed "Headphones" with nothing plugged in. Picking it made it the configured default; WirePlumber passed over it and kept the speaker, so the choice did nothing.

**Cause.** `AudioDevices` listed every `Audio/Sink` and never looked at its card. Whether something is plugged in is the card's word: its routes' `available`.

**Now**
- An output is listed unless its card says `available: no`; `unknown` and `yes` are listed. This is WirePlumber's own rule for what can be the default (`haveAvailableRoutes`): the active route of the node's `card.profile.device` decides, else any route that leads to it. So what is listed is what picking can reach.
- Outputs without a card or without routes (network, virtual, Pro Audio, a Bluetooth card that gives none) are always listed, and so is the output in use.
- The list follows plugging and unplugging. An open Volume pie opens again with the new list, as the Devices pie does, and waits while its dial is in use. "Current" moves in place.
- plasma-pa does nearly the same: its list hides a device whose only port is unavailable. It keeps one with several ports, all unavailable; WirePlumber would not use that one, so it is not listed here.
- On a computer where nothing is plugged into any output, the list is empty, so the Volume glyph shows only if Always show has it (the default).

**Tests**
- `host.audio-devices` `unpluggedOutputsAreNotOffered`: a private PipeWire and WirePlumber with a stand-in card (`tests/host/standincard.h`: a speaker and a headphones route, plugged by the test) and a card without routes. Also shows that WirePlumber ignores the unplugged pick.
- `renderer.timepiece` `indicatorPies`: the open pie follows the outputs and the one in use.

Not checked: a real card. The stand-in gives the routes as the handheld's card was seen to.
