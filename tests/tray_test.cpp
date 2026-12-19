// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which tray apps show (rules 4.12, 4.15; shell settings list "Tray app
// visibility") and the five faces (rule 4.3).

#include "outputkind.h"
#include "tray.h"

#include <QTest>

using namespace ticktock::timepiece;

class TrayTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void byDefaultOnlyWhenItNeedsAttention()
    {
        QCOMPARE(defaultTrayVisibility, TrayVisibility::WhenNeedsAttention);
        QVERIFY(!trayItemShows(TrayStatus::Passive, defaultTrayVisibility, false));
        QVERIFY(!trayItemShows(TrayStatus::Active, defaultTrayVisibility, false));
        QVERIFY(trayItemShows(TrayStatus::NeedsAttention, defaultTrayVisibility, false));
    }

    void headphonesAreTold()
    {
        QVERIFY(isHeadphones("headphone", "", "bluez_output.1"));
        QVERIFY(isHeadphones("", "audio-headset-bluetooth", "bluez_output.1"));
        QVERIFY(isHeadphones("internal", "audio-card-analog", "alsa_output.pci-0000_00_1f.3.HiFi__Headphones__sink"));
        QVERIFY(!isHeadphones("internal", "audio-card-analog", "alsa_output.pci-0000_00_1f.3.HiFi__Speaker__sink"));
        QVERIFY(!isHeadphones("", "", ""));
    }

    void alwaysAndNever()
    {
        QVERIFY(trayItemShows(TrayStatus::Passive, TrayVisibility::Always, false));
        QVERIFY(!trayItemShows(TrayStatus::NeedsAttention, TrayVisibility::Never, false));
        // Always show in the Timepiece pie.
        QVERIFY(trayItemShows(TrayStatus::Passive, TrayVisibility::WhenNeedsAttention, true));
        QVERIFY(!trayItemShows(TrayStatus::Passive, TrayVisibility::Never, true));
    }

    // The maintainer, 2026-12-12: an app with no Tick-Tock setting takes its
    // visibility from Plasma's system tray, matched on its Id.
    // The lists are an example of a desktop's tray.
    // The maintainer, 2026-12-13: Plasma's tray first; otherwise "all
    // non-system tray apps" show, and a system item keeps today's rules.
    void defaultsForAppsAndSystemItems()
    {
        QVERIFY(trayItemIsApp(""));
        QVERIFY(trayItemIsApp("ApplicationStatus"));
        QVERIFY(trayItemIsApp("Communications"));
        QVERIFY(!trayItemIsApp("SystemServices"));
        QVERIFY(!trayItemIsApp("Hardware"));
        const PlasmaTraySettings plasma{false, {"KeePassXC"}, {"spotify-client"}};
        const auto is = [](TrayDefault d, TrayVisibility v, TrayDefaultSource s) { return d.visibility == v && d.source == s; };
        // Named by Plasma's tray: as Plasma has it, apps and system items alike.
        QVERIFY(is(trayDefaultFor(&plasma, "KeePassXC", "ApplicationStatus"), TrayVisibility::Always, TrayDefaultSource::PlasmaShown));
        QVERIFY(is(trayDefaultFor(&plasma, "spotify-client", ""), TrayVisibility::WhenNeedsAttention, TrayDefaultSource::PlasmaHidden));
        QVERIFY(is(trayDefaultFor(&plasma, "KeePassXC", "Hardware"), TrayVisibility::Always, TrayDefaultSource::PlasmaShown));
        QVERIFY(is(trayDefaultFor(&plasma, "spotify-client", "SystemServices"), TrayVisibility::WhenNeedsAttention, TrayDefaultSource::PlasmaHidden));
        // In neither list: an app shows; a system item keeps Plasma's rule.
        QVERIFY(is(trayDefaultFor(&plasma, "Nextcloud", "Communications"), TrayVisibility::Always, TrayDefaultSource::AppShown));
        QVERIFY(is(trayDefaultFor(&plasma, "Nextcloud", ""), TrayVisibility::Always, TrayDefaultSource::AppShown));
        QVERIFY(is(trayDefaultFor(&plasma, "some-daemon", "SystemServices"), TrayVisibility::WhenActive, TrayDefaultSource::PlasmaRule));
        // Show all: every item, system ones too.
        const PlasmaTraySettings all{true, {}, {}};
        QVERIFY(is(trayDefaultFor(&all, "some-daemon", "Hardware"), TrayVisibility::Always, TrayDefaultSource::PlasmaShown));
        // No Plasma tray: an app shows; a system item takes the shell's default.
        QVERIFY(is(trayDefaultFor(nullptr, "Nextcloud", "ApplicationStatus"), TrayVisibility::Always, TrayDefaultSource::AppShown));
        QVERIFY(is(trayDefaultFor(nullptr, "some-daemon", "SystemServices"), defaultTrayVisibility, TrayDefaultSource::ShellDefault));
        QVERIFY(trayItemShows(TrayStatus::Passive, trayDefaultFor(nullptr, "Nextcloud", "").visibility, false));
        QVERIFY(!trayItemShows(TrayStatus::Passive, trayDefaultFor(nullptr, "some-daemon", "Hardware").visibility, false));
        for (const auto source : {TrayDefaultSource::PlasmaShown, TrayDefaultSource::PlasmaHidden, TrayDefaultSource::AppShown,
                                  TrayDefaultSource::PlasmaRule, TrayDefaultSource::ShellDefault}) {
            QVERIFY(!nameOf(source).empty());
        }
    }

    void defaultsFromPlasmasTray()
    {
        const PlasmaTraySettings plasma{false,
                                        {"discord_status_icon_1", "KeePassXC", "KTailctl", "Nextcloud"},
                                        {"AppRun.wrapped", "Claude_status_icon_1", "CoolerControl", "spotify-client"}};
        // shownItems: Always.
        QCOMPARE(trayVisibilityFromPlasma(plasma, "KeePassXC"), TrayVisibility::Always);
        QCOMPARE(trayVisibilityFromPlasma(plasma, "Nextcloud"), TrayVisibility::Always);
        QVERIFY(trayItemShows(TrayStatus::Passive, trayVisibilityFromPlasma(plasma, "KTailctl"), false));
        // hiddenItems: When it needs attention.
        QCOMPARE(trayVisibilityFromPlasma(plasma, "spotify-client"), TrayVisibility::WhenNeedsAttention);
        QVERIFY(!trayItemShows(TrayStatus::Active, trayVisibilityFromPlasma(plasma, "CoolerControl"), false));
        QVERIFY(trayItemShows(TrayStatus::NeedsAttention, trayVisibilityFromPlasma(plasma, "CoolerControl"), false));
        // In neither list: Plasma's own rule, shown while Active or
        // NeedsAttention, not while Passive.
        const TrayVisibility other = trayVisibilityFromPlasma(plasma, "org.kde.kdeconnect");
        QCOMPARE(other, TrayVisibility::WhenActive);
        QVERIFY(!trayItemShows(TrayStatus::Passive, other, false));
        QVERIFY(trayItemShows(TrayStatus::Active, other, false));
        QVERIFY(trayItemShows(TrayStatus::NeedsAttention, other, false));
        // Matched on the exact Id, as Plasma does.
        QCOMPARE(trayVisibilityFromPlasma(plasma, "keepassxc"), TrayVisibility::WhenActive);
        QCOMPARE(trayVisibilityFromPlasma(plasma, "KeePass"), TrayVisibility::WhenActive);
        // Shown wins over hidden, as in Plasma.
        const PlasmaTraySettings both{false, {"App"}, {"App"}};
        QCOMPARE(trayVisibilityFromPlasma(both, "App"), TrayVisibility::Always);
        // showAllItems: Always for every app, hidden ones too.
        PlasmaTraySettings all = plasma;
        all.showAll = true;
        QCOMPARE(trayVisibilityFromPlasma(all, "spotify-client"), TrayVisibility::Always);
        QCOMPARE(trayVisibilityFromPlasma(all, "org.kde.kdeconnect"), TrayVisibility::Always);
        // Always show and Never still act on it.
        QVERIFY(trayItemShows(TrayStatus::Passive, TrayVisibility::WhenActive, true));
        QVERIFY(!trayItemShows(TrayStatus::NeedsAttention, TrayVisibility::Never, false));
    }

    // Maintainer decision 40: "On a schedule".
    void scheduleParsesAndWrites()
    {
        const auto s = parseTraySchedule("Mon-Fri 09:00-17:00; Sat, Sun 22:00-02:00");
        QVERIFY(s);
        QCOMPARE(s->size(), size_t(2));
        QCOMPARE((*s)[0], (TrayScheduleRange{0x1f, 9 * 60, 17 * 60}));
        QCOMPARE((*s)[1], (TrayScheduleRange{0x60, 22 * 60, 2 * 60}));
        QCOMPARE(formatTraySchedule(*s), std::string("Mon,Tue,Wed,Thu,Fri 09:00-17:00; Sat,Sun 22:00-02:00"));
        QCOMPARE(parseTraySchedule(formatTraySchedule(*s)), s);
        // A span round the week's end, and 24:00 as the end of the day.
        QCOMPARE(parseTraySchedule("Sat-Mon 08:00-24:00")->front(), (TrayScheduleRange{0x61, 8 * 60, 0}));
        QVERIFY(parseTraySchedule("")->empty());
        QVERIFY(!parseTraySchedule("Mon 9:00-17:00"));
        QVERIFY(!parseTraySchedule("Someday 09:00-17:00"));
        QVERIFY(!parseTraySchedule("Mon 09:00"));
        QVERIFY(!parseTraySchedule("Mon 09:60-10:00"));
    }

    void scheduleActive()
    {
        const TraySchedule work = *parseTraySchedule("Mon-Fri 09:00-17:00");
        QVERIFY(trayScheduleActive(work, 1, 9 * 60));
        QVERIFY(trayScheduleActive(work, 5, 17 * 60 - 1));
        QVERIFY(!trayScheduleActive(work, 5, 17 * 60));
        QVERIFY(!trayScheduleActive(work, 6, 12 * 60));
        // Past midnight: Friday 22:00 to Saturday 02:00, not Friday 01:00.
        const TraySchedule night = *parseTraySchedule("Fri 22:00-02:00");
        QVERIFY(trayScheduleActive(night, 5, 23 * 60));
        QVERIFY(trayScheduleActive(night, 6, 60));
        QVERIFY(!trayScheduleActive(night, 5, 60));
        QVERIFY(!trayScheduleActive(night, 6, 2 * 60));
        // Sunday night runs into Monday.
        QVERIFY(trayScheduleActive(*parseTraySchedule("Sun 23:00-01:00"), 1, 30));
        // The whole day.
        QVERIFY(trayScheduleActive(*parseTraySchedule("Wed 00:00-00:00"), 3, 23 * 60 + 59));
        QVERIFY(!trayScheduleActive({}, 3, 600));
    }

    void scheduleFallsBackToTheDefault()
    {
        const TraySchedule work = *parseTraySchedule("Mon-Fri 09:00-17:00");
        QCOMPARE(effectiveTrayVisibility(TrayVisibility::Never, work, 2, 10 * 60), TrayVisibility::Never);
        QCOMPARE(effectiveTrayVisibility(TrayVisibility::Never, work, 2, 18 * 60), defaultTrayVisibility);
        QCOMPARE(effectiveTrayVisibility(TrayVisibility::Always, {}, 7, 0), TrayVisibility::Always);
    }

    // Maintainer decision 40: "Per screen".
    void perScreen()
    {
        QVERIFY(trayShowsOnScreen(true, {}, "DP-1"));
        QVERIFY(trayShowsOnScreen(false, {"eDP-1", "DP-1"}, "DP-1"));
        QVERIFY(!trayShowsOnScreen(false, {"eDP-1"}, "DP-1"));
        QVERIFY(!trayShowsOnScreen(false, {}, "DP-1"));
    }

    void names()
    {
        QCOMPARE(trayStatusNamed("NeedsAttention").value(), TrayStatus::NeedsAttention);
        QVERIFY(!trayStatusNamed("Bogus"));
        for (TrayVisibility v : {TrayVisibility::Always, TrayVisibility::WhenNeedsAttention, TrayVisibility::Never, TrayVisibility::WhenActive}) {
            QCOMPARE(trayVisibilityNamed(nameOf(v)).value(), v);
        }
        int n = 0;
        for (ClockFace f : allFaces) {
            QCOMPARE(faceNamed(nameOf(f)).value(), f);
            QVERIFY(!labelOf(f).empty());
            ++n;
        }
        QCOMPARE(n, 5);
        QCOMPARE(nameOf(defaultFace), std::string_view("classic"));
    }
};

QTEST_GUILESS_MAIN(TrayTest)
#include "tray_test.moc"
