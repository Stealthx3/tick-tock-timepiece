# tick-tock-timepiece

The Timepiece for Tick-Tock, the pie-driven shell for KDE Plasma. Release 1, component 6.

Part of the Tick-Tock release 1 candidate: install the [.deb from tick-tock-shell](https://github.com/Stealthx3/tick-tock-shell/releases/tag/v0.1.0-rc.20261212).

The clock button and its five faces, the core and bands, the status pie, tray app pies and the Timepiece pie, and getting out of the way: dodge, bead, sliver and behind fullscreen, across the ten placements.

| | |
|---|---|
| Depends on | tick-tock-pie-engine, tick-tock-controls, tick-tock-context-pies. |
| Builds on | libclock's `AlignedTimer`, the StatusNotifierWatcher, libdbusmenuqt, layer-shell, the plasma window-management protocol. |
| First prototype | The clock and one status band on a layer-shell surface, with the status pie opening from the band. |
| Done when | Dodge, bead, sliver and behind-fullscreen match their plates (pp. 94 to 97) on a real multi-window desktop. |
| Check first | That the window-management protocol reports enough to drive dodge, sliver and behind. |
| Design sources | Artbook ch. 4, rules 4.1 to 4.21 (pp. 81 to 102); case study pp. 46 to 50; Planning folder sketch `The timepiece.png`. |

## Screenshots

Screenshots of The Timepiece from the release 1 candidate's code, taken in a nested KWin at 1366 × 768 in the Ember theme, shown at 2x over a plain backdrop.

<table>
<tr>
<td width="50%"><img src="docs/readme/timepiece-pie.png" alt="The Timepiece pie fanned out above the clock at the bottom edge: Move (with Position and Size), Clock face, Calendar, Always show, Order, Notifications, Accessibility and Configure, with the hub plate reading Timepiece, Settings."></td>
<td width="50%"><img src="docs/readme/status-pie.png" alt="The status pie opened from the status band: Wi-Fi, Bluetooth, Brightness, Volume, Do not disturb, Night light, Battery and Tray apps around a hub reading Status."></td>
</tr>
<tr>
<td><sub><b>The Timepiece pie.</b> Right-click the clock for its settings, as a half fan from the edge.</sub></td>
<td><sub><b>The status pie,</b> opened from the status band beside the clock.</sub></td>
</tr>
<tr>
<td colspan="2"><img src="docs/readme/timepiece-placements.png" alt="The clock between its status and tray bands at four placements: bottom center, the bottom-right corner, the left side and top center. The band ends are round." width="50%"></td>
</tr>
<tr>
<td colspan="2"><sub><b>Four of the ten placements.</b> The clock sits between the status band and the tray band; the band ends are round.</sub></td>
</tr>
</table>

## Roadmap

Tick-Tock grows one form factor at a time, on the same pie engine. Every release keeps the earlier ones working.

| Release | What it adds | First hardware |
|---|---|---|
| **Release 1** (release candidate now) | The desktop and laptop shell on KDE Plasma 6 (Wayland): the home pie and search, controls inside the pie, context pies, the Timepiece, notifications, the window overview, the Table and widgets, and themes. Mouse, touchpad, keyboard, pen and touch screen. Shipped as a `.deb` for Ubuntu 26.04. | A Linux desktop and a 2016 laptop as the low-end floor |
| **Release 1.5** | Gestures and game controllers on the desktop: shared hold timings, a gesture vocabulary in the input layer, and SDL3 controllers working alongside KWin. | The same machines, plus a desktop controller |
| **Release 2** | PC handhelds: a 10-foot-friendly layout driven by the controls and the touch screen. | Steam Deck |
| **Release 3** | The living room: TV and remote, with a game mode. | A home theater PC |
| **Release 4** | Tablets. | A Linux tablet |
| **Later** | Phones, watches and XR, on thin hosts around the same portable core. | |

Alongside the releases, **Tick-Tock OS** is planned: an Ubuntu 26.04 LTS based distribution with Tick-Tock as its default session, starting after the first package release.

License: GPL-2.0-or-later.

Visibility: public on GitHub (decided 29 Nov 2026) until the project owner says otherwise.
