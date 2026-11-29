// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "moduleinfo.h"

#include <ticktock_timepiece.h>

QString ModuleInfo::coreVersion() const
{
    const auto v = ticktock::timepiece::version();
    return QString::fromUtf8(v.data(), static_cast<qsizetype>(v.size()));
}

#include "moc_moduleinfo.cpp"
