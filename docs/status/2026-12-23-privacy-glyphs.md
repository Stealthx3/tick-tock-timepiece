# 2026-12-23 · Camera and screen sharing glyphs (feat/privacy-glyphs)

**Status:** ready for review. Missing tools lines 9 and 10 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved, 2026-12-22). Batch 4 of the missing tools.

## What it does

- `src/host/capturestatus.{h,cpp}`: PipeWire through WirePlumber, as the microphone glyph reads it.
  - It finds the apps' video capture streams (`Stream/Input/Video`) that are running, and follows each one's link to the video source it reads.
  - A source on a camera device (`device.api` v4l2 or libcamera, or `media.role` Camera) is the camera. Any other video source (KWin's screen cast, a portal's, a virtual camera) counts as the screen.
  - Built with the microphone (WirePlumber's development files).
- **Glyphs** `camera` and `screen`, right after the microphone. They show only while an app records or captures, in amber as the microphone (rule 4.12, decision 32). Their hub says who; their pies name the apps. Nothing can be stopped from there: the portal offers no way. Not offered in Always show.
- Wording is PLACEHOLDER.

## Tests

- `host.capture-status`: source kinds; who records and who captures, from streams, links and sources (running only, each app once, sorted, unlinked or unknown sources left out).
- `renderer.timepiece` `cameraAndScreenGlyphs`: amber glyphs as apps come and go; the screen pie's apps and hub. It saves the pictures.
- Both pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).
- Not tested against a real PipeWire with a video stream. The microphone's real-PipeWire test makes audio streams only, and a video one needs format negotiation; a check on the Dell (a video call, a screen share) is on the open points.

## Open points

- A hand check on the Dell: a webcam app and a screen share (Spectacle's recording or a browser's), for the links and source properties as KWin and the portal give them.
- **Icons:** Ember has `tt-camera` and `tt-cast` (used for the screen). A screen-sharing glyph of its own would read better than Cast. For the icon thread.
- Location in use (GeoClue) is left out, as the table says.
