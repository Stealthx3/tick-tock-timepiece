// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ticktock_timepiece.h"
#include "ticktock_timepiece_version.h"

namespace ticktock::timepiece
{
std::string_view version() noexcept
{
    return TICKTOCK_TIMEPIECE_VERSION_STRING;
}
}
