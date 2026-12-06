<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->
# The Timepiece and screen readers (phase 7.1)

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

Decorative items (pills, ticks, the clock face's marks, the sliver) are not
exposed. Nothing is announced when The Timepiece dodges, folds or fades. No new
keyboard focus behaviour was added.

Proof: the nested e2e case `a11y` (`tests/e2e/atspi-surface.py`, which needs
python3-gi and at-spi2-core) starts The Timepiece with accessibility on and
expects these roles, names and values on the bus.

Not done here: activating a button through the accessibility bus (no
`Accessible.onPressAction`): that would be new behaviour for the integration
session to decide.
