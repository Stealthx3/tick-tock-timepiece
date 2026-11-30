// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which tray apps show (rules 4.12, 4.15; shell settings list "Tray app
// visibility") and the five faces (rule 4.3).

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

    void alwaysAndNever()
    {
        QVERIFY(trayItemShows(TrayStatus::Passive, TrayVisibility::Always, false));
        QVERIFY(!trayItemShows(TrayStatus::NeedsAttention, TrayVisibility::Never, false));
        // Always show in the Tray pie.
        QVERIFY(trayItemShows(TrayStatus::Passive, TrayVisibility::WhenNeedsAttention, true));
        QVERIFY(!trayItemShows(TrayStatus::Passive, TrayVisibility::Never, true));
    }

    void names()
    {
        QCOMPARE(trayStatusNamed("NeedsAttention").value(), TrayStatus::NeedsAttention);
        QVERIFY(!trayStatusNamed("Bogus"));
        for (TrayVisibility v : {TrayVisibility::Always, TrayVisibility::WhenNeedsAttention, TrayVisibility::Never}) {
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
