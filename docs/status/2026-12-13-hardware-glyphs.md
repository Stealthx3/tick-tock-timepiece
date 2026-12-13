# Status glyphs show while their hardware exists (2026-12-13, branch `feat/hardware-glyphs`)

## Done

- The maintainer, 2026-12-13: "System tray apps like bluetooth, wifi, etc, should show in the band when hardware is present, by default, unless otherwise configured."
- With no setting of its own, a hardware glyph shows while its hardware exists, live as it comes and goes:
  - **Volume:** an audio output exists (the host's AudioDevices outputs).
  - **Network:** any network device exists, wired or Wi-Fi (integration's adjustment). The host's NetworkStatus now also reports `hasWired` (an Ethernet device) and `wired` (a wired connection is active), read with the devices it already watched. The glyph shows the wired state on a wired connection with no Wi-Fi one: `network-wired` from the Plasma icon theme, a PLACEHOLDER until tick-tock-themes draws `tt-wired`. Otherwise it shows Wi-Fi or offline as before.
  - **Bluetooth:** an adapter exists (as before).
  - **Battery:** a battery exists (UPower reports a percentage). A desktop has no battery glyph.
- Plasma's tray hiding the plasmoid (`hiddenItems` naming `org.kde.plasma.volume`, `org.kde.plasma.networkmanagement`, `org.kde.plasma.bluetooth` or `org.kde.plasma.battery`) brings back rule 4.12 for it: shown while off, low or in use.
- Without the hardware, a glyph also follows rule 4.12. The microphone and VPN glyphs keep rule 4.12 unchanged.
- **Configure…** lists Volume, Network, Bluetooth and Battery above the tray apps, with the same Shows box: Always, When it needs attention (rule 4.12) or Never. The setting is kept under `status:<id>` and wins over the default. Never wins over Always show, as for tray apps. With no setting, the box says what applies: "Shown (hardware present)", "Hidden (no hardware)" or "Hidden (Plasma's tray)". A status glyph has no schedule or screens, so those controls are left out of its row.
- Tests:
  - the new renderer test `hardwareGlyphs`: fake devices (no hardware, then each appears, Wi-Fi alone, unplugged), the network glyph's wired and Wi-Fi icons, Plasma's tray hiding the battery, settings of their own winning, and Configure…'s rows and wording;
  - `statusSourcesShow` and the end of `statusPieControls` (rule 4.12) now run with Plasma's tray hiding the battery, since the fake power has one; `traySettingsWindow` expects the four status rows before the apps.

## Open points

- The `network-wired` icon is the Plasma theme's, a PLACEHOLDER for a Tick-Tock glyph.

## Interface needs

- tick-tock-themes: a `tt-wired` glyph for the network on a wired connection.
