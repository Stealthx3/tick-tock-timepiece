// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <ticktock_timepiece.h>

#include <cstdio>

int main()
{
    const auto v = ticktock::timepiece::version();
    std::printf("found tick-tock-timepiece %.*s\n", int(v.size()), v.data());
    return v.empty() ? 1 : 0;
}
