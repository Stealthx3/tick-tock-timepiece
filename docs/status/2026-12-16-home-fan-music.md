# 2026-12-16: Music in the home fan from the clock (in review, branch `home-fan-music`)

**Asked** (integration): the maintainer opens home from the clock a lot, so Music has to work there as in the home pie.

**Done.** With a player open, Music in the clock's home fan opens the music control; without one it starts the default music app, and the fan stays and says so when it can't. The slice changes under the open fan when a player opens or goes. [The fan and the control](../readme/music-from-the-clock.png), at the bottom and the right edge, at scale 1.25.

- **tick-tock-home decides all of it** (`HostMenu`, `ActivateStaying`, `MenuItemChanged`; its `docs/status/2026-12-16-home-for-hosts.md`). `HomeLink` calls them, and `src/host/homemusic.h` passes the answers on to the open fan. Nothing is copied from there.
- **The player source** (tick-tock-controls' `MediaPlayerSource`, with the volume dial's binding) is made when the home fan first opens, so this adds no watching of players before that.
- **Older parts:** with a tick-tock-home, controls or pie engine from before this, the fan is as it was.
- `Timepiece.qml` and `ClockFace.qml` are untouched.
- New test hooks on D-Bus: `MusicArea` and `HubText`.

**Tests.**
- `host.home-link`: the three calls, a refusal, and a home that goes away while it is asked.
- `e2e.homemusic`, with the real tick-tock-home: each state, a player opening and going, and the control with its pills and both beads whole on screen at all ten placements.

**Open.** At the bottom centre the control sits about 20 px left of the clock. The pie engine moves it clear of the clock and its bands, and the bands are longer on one side.
