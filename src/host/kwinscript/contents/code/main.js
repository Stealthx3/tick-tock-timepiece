// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A KWin script (not a compiled plugin), as tick-tock-home's Meta: Meta+Alt+T
// opens The Timepiece's status pie at its band, with the keyboard (TP-15,
// maintainer decision of 2026-12-08; tick-tock-input's matrix format 12 row
// `summon-status`). Not Meta+Alt+S, which starts Orca. With another
// Tick-Tock pie open (it owns org.ticktock.ActivePie), the key is that pie's
// Meta quick-select, so nothing opens here.
registerShortcut("tick-tock-timepiece-status", "Tick-Tock: open the status pie", "Meta+Alt+T", function () {
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "org.ticktock.ActivePie", function (open) {
        if (!open) {
            callDBus("org.ticktock.Timepiece", "/Timepiece", "org.ticktock.Timepiece", "OpenFan", "status");
        }
    });
});
