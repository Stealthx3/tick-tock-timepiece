<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->
# The Timepiece and screen readers (phase 7.1, rechecked 2026-12-11)

The pies follow the pie engine's convention (its docs/accessibility.md). This
covers the rest of The Timepiece's surface:

| Item | Role | Name | Value (description) |
| --- | --- | --- | --- |
| a band | group | Status, or Tray apps | none |
| a status icon | button | its label (Volume, Network...) | its state, as the hub says it (62%, Off, a network's name) |
| a tray app icon | button | the app's title | "Needs attention" when it does |
| recall | button | Notifications | "3 waiting", or "None waiting" |
| overview | button | Window overview | "Not available" without tick-tock-windows |
| the clock | button | "Clock, opens the home pie"; folded into the bead "The Timepiece, folded" | the time, HH:mm |

The pies The Timepiece opens (home, the status pie, indicator pies, tray app
pies, the Timepiece pie and its rings, the Notifications ring among them)
follow the engine's convention: each level a popup menu named by the item
that opened it, each slice a named menu item, Do not disturb a checkable one.

Decorative items (pills, ticks, the clock face's marks, the sliver and its
attention marks) are not exposed. Nothing is announced when The Timepiece
dodges, folds or fades. No new keyboard focus behaviour was added.

A screen reader's press does what a click does (TP-15, #130): the clock opens
the home pie, recall and the overview act as their clicks, a status icon opens
its indicator pie, and a tray app icon activates the app (a menu-only app opens its menu). Input's shortcut opens the
status pie (`OpenFan("status")`, e2e `statuskey`).

The icons in a band are kept by key (#140): an icon a setting adds comes onto
the bus with its name, and one it takes out leaves the tree.

Proof: the nested e2e case `a11y` (`tests/e2e/atspi-surface.py`, which needs
python3-gi and at-spi2-core) starts The Timepiece with accessibility on and
expects these roles, names and values on the bus. It presses the clock
through the bus (the home pie opens), changes Always show and checks that the
added icon is there and the removed one is gone, and reads the status pie and
the Timepiece pie's Notifications ring (Do not disturb, Hide delay).
