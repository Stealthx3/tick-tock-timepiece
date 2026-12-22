# 2026-12-22 · Removable devices glyph and pie (feat/removable-media)

**Status:** draft. Asked by the maintainer on 2026-12-22: the Timepiece's equivalent of Plasma's Disks & Devices applet (`org.kde.plasma.devicenotifier`). Pictures go to the maintainer before it is queued.

## What it does

- **Backend:** Solid (KDE Frameworks), as Plasma's applet: `src/host/removabledevices.{h,cpp}`. The same choice of devices as Plasma's `storageinfo.cpp`: volumes with a file system (or locked encrypted ones) on removable or hot-pluggable drives, optical discs, phones (MTP) and cameras. The machine's own disks never show. One device per drive; its partitions are its volumes. Built only when `KF6Solid` is found (it always is with Plasma); otherwise the glyph is left out.
- **Glyph:** `devices`, after VPN and before Battery, shown only while a device is connected (rule 4.12, "in use"). It is the newest device's icon (USB stick, SD card, drive, disc, phone, camera). Not offered in Always show: an empty glyph says nothing.
- **Pie:** one device: its actions at once, the hub naming it (Open, Mount when not mounted, Safely remove or Eject, Removable devices settings…). Several: one slice per device with its state (how full, its size when not opened, Safe to remove, Removing…, an error), each opening its actions, then Removable devices settings… (`kcm_device_automounter`, as Plasma's). A drive with several partitions: one slice per partition (Open, Mount or Unmount) and Safely remove for all of it. Open mounts first, as Plasma's default action. A phone or camera opens `mtp:/` or `camera:/` in the file manager. The pie follows the devices while it is open.
- **Unmount, Safely remove and Eject are plain slices, not pulled.** Rule 2.14 and decision 17 make *destructive* slices pulls: delete, move to trash, Quit, Dismiss. Unmounting loses nothing, and the system refuses while files are open, so it is not destructive. Rule followed: 2.14 by its own words ("destructive actions"); the maintainer may decide otherwise.
- **Notices,** through org.freedesktop.Notifications (Tick-Tock's notifications serve it), app "Removable devices", one per device at a time (a newer one replaces it):
  - plugged in: "Connected", with Open; transient, so it never waits in recall;
  - Safely remove done: "Safe to remove", transient;
  - an error: kept; a device pulled out while mounted with no Safely remove: kept, with a warning.
- **Errors:** a failed mount, unmount or eject is kept on its volume (and so on its device's slice) until the next action there, and sent as a notice. A busy device names the apps holding files open (`lsof -t`, names from `/proc`, as Plasma does): "In use by dolphin, kate". Wording follows Plasma's `messageinfo.cpp`; PLACEHOLDER until a plate has words.

## Tests

- `tick-tock-timepiece.host.removable-devices`: words, sizes, kinds, the pulled-out rule; then the class on Solid's fake backend (`SOLID_FAKEHW` with `tests/e2e/devices.xml`): the internal disk is hidden, partitions group, mount, a failed mount, Safely remove (no pulled notice after it), a drive pulled out while mounted (one notice), plugged back (one notice).
- `tick-tock-timepiece.e2e.devices` (nested headless KWin, the same fake backend, nothing real mounted): the glyph with one device and gone with the last; the one-device pie; four devices with their states; a drive's two partitions; Mount; a failed mount in the hub; Safely remove; one notice for a drive pulled out. It also takes the six pictures.
- New test properties on the test D-Bus interface: `SliceDescriptions`, `HubDescription`.
- On the Dell (2026-12-22): the new host test and the e2e case `devices` (16 of 16 checks) pass; e2e `show`, `statuspie` and `statuskey` pass; every other non-e2e test passes except `renderer.timepiece`, which fails the same way on untouched `origin/main` there (32 failures, ThemedLook binding-loop warnings and `aTrayAppsMenuIsFollowed`, from the Dell's tick-tock-themes module built 2026-12-15). CI on GitHub is the gate for that one.

## Open points

- **The fan's hub shows only a name.** At an edge the hub is half off screen and the engine draws no second line there, so an error or "Safe to remove" reads in the notice and on the partition level, not in the fan's hub. Same for every indicator pie today.
- **Icons:** Ember has `tt-open`, `tt-phone`, `tt-camera`, `tt-settings`, `tt-warning`, `tt-check`. Missing, Breeze stands in: USB stick (`drive-removable-media-usb-pendrive`), external drive (`drive-harddisk`), SD card (`media-flash-sd-mmc`), optical disc (`media-optical`), partition (`drive-partition`), Mount (`drive-removable-media`), Eject or Safely remove (`media-eject`), and a band glyph for "removable devices" in general. For the icon thread.
- **Fullness of a fake device** reads the test folder's file system; real devices read their own.
- Not built: Plasma's "unmount all" (only for non-removable disks there), repair and file system check (Plasma 6.3+ offers them for some file systems), and an encrypted volume's unlock prompt beyond what Solid shows itself.

## Interface needs

- tick-tock-shell: `libkf6solid-dev` (Debian, Ubuntu), `kf6-solid-dev` (neon), `solid` (Arch): Stealthx3/tick-tock-shell#141 (draft). The Fedora spec needs `kf6-solid-devel`.
- tick-tock-themes: the icons above, when the icon thread draws them.
