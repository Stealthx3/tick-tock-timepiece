// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Host layer of tick-tock-timepiece: Plasma-facing code. Milestone M0 placeholder.

#pragma once

namespace ticktock::timepiece::host
{
/// True once the host layer is linked; the real API arrives with the component.
bool available() noexcept;
}
