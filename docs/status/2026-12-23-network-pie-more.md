# 2026-12-23 · Network pie: Airplane mode, the hotspot, the saved VPNs (feat/network-pie-more)

**Status:** ready for review. Missing tools lines 6, 7 and 8 (`Planning phase/Timepiece-missing-tools-2026-12-22.md`; the maintainer approved them all, 2026-12-22). Batch 2 of the missing tools.

## What it does

All three work the way Plasma's network applet (plasma-nm) does.

- **Airplane mode (line 6):** a flip, `airplane-mode`.
  - On: Wi-Fi, mobile broadband and Bluetooth go off, and what was on is remembered. plasma-nm's `[General] AirplaneModeEnabled` is written, so Plasma's applet and the Timepiece agree, and the Timepiece follows it live.
  - Off: what was on comes back. Wi-Fi also comes back when someone else turned airplane mode on.
  - While it is on, the Network glyph shows as an airplane (`network-flightmode-on`) and its hub reads "Airplane mode".
- **Hotspot (line 7):** a flip, `hotspot`.
  - On, it starts a volatile access point connection on the Wi-Fi device: shared IPv4, WPA2, plasma-nm's `HotspotName` and `HotspotPassword`. When no password is kept yet, one is made as plasma-nm makes it (26 hex digits) and kept for both.
  - The hotspot's connection is no longer taken for the network joined.
  - It is dimmed without Wi-Fi.
- **VPN (line 8):** a slice opening the saved VPN and WireGuard connections. Choosing one connects it; the connected one disconnects. They are read again when the pie opens.
- **Eight slots at most** (more would make the whole level a reel, rule 2.21): Wi-Fi, up to three networks (else two and "More networks" with the rest), Airplane mode, Hotspot, VPN when there are saved VPNs, Network settings….
- Mobile broadband: `NetworkStatus.wwanEnabled` and `setWwanEnabled()`, for airplane mode.
- Wording is PLACEHOLDER.

## Tests

- `host.status-sources`, `hotspotVpnsAndAirplane`, against stand-in NetworkManager and BlueZ services:
  - the hotspot's connection as plasma-nm makes it, the password made and kept, the hotspot not taken for the Wi-Fi name, and stopping it;
  - the saved VPNs (WireGuard counts, Wi-Fi does not), and activating one;
  - airplane mode on and off, with the radios and plasma-nm's flag.
  - plasma-nm's settings are written in Qt's test folder, never the person's.
- `renderer.timepiece`, `networkPieMore`: airplane mode shows the glyph and its hub; six networks, the hotspot and two VPNs in eight slots; the hotspot's second line; choosing a VPN. It also saves the pictures, through a new helper (`keepPicture`, when `TICKTOCK_TEST_KEEP` is set).
- All pass in a whole-shell build in `ticktock-dev:arch-plasma` (2026-12-23; the Dell was unreachable).

- **Hotspot details** (the maintainer, 2026-12-22): while the hotspot is up, a Hotspot details slice opens a window of its own, as Tray settings (`HotspotCard.qml`). It shows the name, the whole password readable, and a QR code a phone scans to join (`WIFI:T:WPA;S:<name>;P:<password>;;`, through KDE's Prison, loaded only where installed). It closes when the hotspot goes off. The password is never logged or printed by the tests.

## Open points

- **Icons:** Ember has `tt-hotspot`, `tt-vpn`, `tt-wifi`. Missing, Breeze stands in: airplane mode (`network-flightmode-on`), for the slice and the glyph. For the icon thread.
- This branch and #195 (battery) both add test bindings and both change the binding count in `statusPieControls`; the second to merge needs main merged in.
