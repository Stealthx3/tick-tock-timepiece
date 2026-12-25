// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "animationspeed.h"

#include <KConfigGroup>

#include <QHash>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
const QHash<QString, double> &steps()
{
    static const QHash<QString, double> scales{{u"off"_s, 0.0},      {u"faster"_s, 0.5}, {u"fast"_s, 2.0 / 3},
                                               {u"standard"_s, 1.0}, {u"slow"_s, 2.0},   {u"slower"_s, 2.0}};
    return scales;
}
} // namespace

namespace AnimationSpeed
{
double scaleForStep(const QString &step)
{
    return steps().value(step, 1.0);
}

bool isKnownStep(const QString &step)
{
    return steps().contains(step);
}

double allEffectsFactor(const KConfig &kdeglobals, const KConfig &ticktockrc)
{
    const KConfigGroup plasma(&kdeglobals, u"KDE"_s);
    if (plasma.hasKey(u"AnimationDurationFactor"_s)) {
        return std::max(0.0, plasma.readEntry(u"AnimationDurationFactor"_s, 1.0));
    }
    const KConfigGroup old(&ticktockrc, u"Animation"_s);
    if (!old.readEntry(u"MovedToPlasma"_s, false)) {
        const QString step = old.readEntry(u"AllEffects"_s, QString());
        if (isKnownStep(step)) {
            return scaleForStep(step);
        }
    }
    return 1.0;
}

double effectFactor(const QString &step, const KConfig &kdeglobals, const KConfig &ticktockrc)
{
    return isKnownStep(step) ? scaleForStep(step) : allEffectsFactor(kdeglobals, ticktockrc);
}
} // namespace AnimationSpeed
