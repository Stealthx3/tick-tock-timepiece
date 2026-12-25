// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The global animation speed: Plasma's own key first, the older Tick-Tock key
// while it has not moved (settings fold, phase 3). Read only: this code never
// writes kdeglobals or the MovedToPlasma marker (tick-tock-themes does).

#pragma once

#include <KConfig>

#include <QString>

namespace AnimationSpeed
{
/// A speed name's scale: off 0, faster 0.5, fast 2/3, standard 1, slower 2,
/// slow 2 (no longer offered: an old stored one is half speed). Anything else
/// is standard; use isKnownStep() to tell.
double scaleForStep(const QString &step);
bool isKnownStep(const QString &step);

/// The all-effects factor, in this order:
///  1. kdeglobals [KDE] AnimationDurationFactor, when set (negative is 0);
///  2. else, unless ticktockrc [Animation] MovedToPlasma is true, a known
///     step in [Animation] AllEffects;
///  3. else 1.
double allEffectsFactor(const KConfig &kdeglobals, const KConfig &ticktockrc);

/// A per-effect key (for example [Timepiece] TimepieceSpeed) when it holds a
/// known step, else allEffectsFactor().
double effectFactor(const QString &step, const KConfig &kdeglobals, const KConfig &ticktockrc);
} // namespace AnimationSpeed
