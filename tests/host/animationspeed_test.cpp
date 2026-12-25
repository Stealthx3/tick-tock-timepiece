// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The global animation speed: Plasma's kdeglobals key wins; the older
// [Animation] AllEffects counts while Plasma's key is absent and MovedToPlasma
// is not true; a per-effect key still wins; a change of kdeglobals is seen.

#include "animationspeed.h"

#include <KConfigGroup>
#include <KConfigWatcher>
#include <KSharedConfig>

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using namespace Qt::StringLiterals;

class AnimationSpeedTest : public QObject
{
    Q_OBJECT

private:
    static void clear(const QString &file)
    {
        const auto c = KSharedConfig::openConfig(file);
        for (const QString &g : c->groupList()) {
            c->deleteGroup(g);
        }
        c->sync();
    }
    static void put(const QString &file, const char *group, const char *key, const QVariant &value, KConfig::WriteConfigFlags flags = KConfig::Normal)
    {
        const auto c = KSharedConfig::openConfig(file);
        KConfigGroup(c, QString::fromLatin1(group)).writeEntry(key, value, flags);
        c->sync();
    }
    static double all()
    {
        const auto g = KSharedConfig::openConfig(u"kdeglobals"_s);
        const auto t = KSharedConfig::openConfig(u"ticktockrc"_s);
        g->reparseConfiguration();
        t->reparseConfiguration();
        return AnimationSpeed::allEffectsFactor(*g, *t);
    }
    static double effect(const QString &step)
    {
        const auto g = KSharedConfig::openConfig(u"kdeglobals"_s);
        const auto t = KSharedConfig::openConfig(u"ticktockrc"_s);
        g->reparseConfiguration();
        t->reparseConfiguration();
        return AnimationSpeed::effectFactor(step, *g, *t);
    }

private Q_SLOTS:
    void init()
    {
        QStandardPaths::setTestModeEnabled(true);
        clear(u"kdeglobals"_s);
        clear(u"ticktockrc"_s);
    }
    void steps()
    {
        QCOMPARE(AnimationSpeed::scaleForStep(u"off"_s), 0.0);
        QCOMPARE(AnimationSpeed::scaleForStep(u"faster"_s), 0.5);
        QCOMPARE(AnimationSpeed::scaleForStep(u"fast"_s), 2.0 / 3);
        QCOMPARE(AnimationSpeed::scaleForStep(u"standard"_s), 1.0);
        QCOMPARE(AnimationSpeed::scaleForStep(u"slow"_s), 2.0);
        QCOMPARE(AnimationSpeed::scaleForStep(u"slower"_s), 2.0);
        QCOMPARE(AnimationSpeed::scaleForStep(u"bogus"_s), 1.0);
        QVERIFY(!AnimationSpeed::isKnownStep(u"bogus"_s));
    }
    void nothingSetIsStandard()
    {
        QCOMPARE(all(), 1.0);
    }
    void plasmaKeyWins()
    {
        put(u"ticktockrc"_s, "Animation", "AllEffects", u"slower"_s);
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", 0.5);
        QCOMPARE(all(), 0.5);
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", 3.0);
        QCOMPARE(all(), 3.0);
    }
    void plasmaZeroIsInstantAndNegativeIsZero()
    {
        put(u"ticktockrc"_s, "Animation", "AllEffects", u"slower"_s);
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", 0.0);
        QCOMPARE(all(), 0.0);
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", -2.0);
        QCOMPARE(all(), 0.0);
    }
    void allEffectsWhenPlasmaAbsentAndNotMoved()
    {
        put(u"ticktockrc"_s, "Animation", "AllEffects", u"slower"_s);
        QCOMPARE(all(), 2.0);
        put(u"ticktockrc"_s, "Animation", "AllEffects", u"faster"_s);
        QCOMPARE(all(), 0.5);
        put(u"ticktockrc"_s, "Animation", "MovedToPlasma", false);
        QCOMPARE(all(), 0.5);
        put(u"ticktockrc"_s, "Animation", "AllEffects", u"nonsense"_s);
        QCOMPARE(all(), 1.0);
    }
    void allEffectsIgnoredAfterMoved()
    {
        put(u"ticktockrc"_s, "Animation", "AllEffects", u"slower"_s);
        put(u"ticktockrc"_s, "Animation", "MovedToPlasma", true);
        QCOMPARE(all(), 1.0); // Plasma KCM deleted its key at 1x: standard
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", 0.5);
        QCOMPARE(all(), 0.5);
    }
    void perEffectKeyStillWins()
    {
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", 0.5);
        QCOMPARE(effect(u"slower"_s), 2.0);
        QCOMPARE(effect(u"off"_s), 0.0);
        QCOMPARE(effect(QString()), 0.5); // absent: the all-effects factor
        QCOMPARE(effect(u"bogus"_s), 0.5); // unknown: the same
    }
    void liveChangeOfKdeglobals()
    {
        // The same watcher the host uses, on a private config folder.
        const auto plasma = KSharedConfig::openConfig(u"kdeglobals"_s);
        auto watcher = KConfigWatcher::create(plasma);
        QSignalSpy spy(watcher.data(), &KConfigWatcher::configChanged);
        QCOMPARE(all(), 1.0);
        put(u"kdeglobals"_s, "KDE", "AnimationDurationFactor", 2.0, KConfig::Notify);
        if (!spy.wait(3000)) {
            QSKIP("no session bus: the change signal cannot arrive here");
        }
        QCOMPARE(spy.constFirst().constFirst().value<KConfigGroup>().name(), u"KDE"_s);
        QCOMPARE(all(), 2.0);
    }
};

QTEST_GUILESS_MAIN(AnimationSpeedTest)
#include "animationspeed_test.moc"
