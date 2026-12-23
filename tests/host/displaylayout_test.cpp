// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Display list's layouts (displaylayout.h): what Extend, Mirror and one
// screen make of the connected screens, and which the screens are in now.

#include "displaylayout.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace Displays;

namespace
{
// A laptop's built-in screen, primary, and a monitor to its right.
QList<Screen> twoScreens()
{
    return {Screen{2, false, true, QSize(2560, 1440), QPoint(1280, 0), 0}, Screen{1, true, true, QSize(1280, 800), QPoint(0, 0), 0}};
}
}

class DisplayLayoutTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void extendSideBySide()
    {
        const QList<Placement> p = arrange(twoScreens(), u"extend"_s);
        QCOMPARE(p.size(), 2);
        QCOMPARE(p.at(0).id, 1); // left to right as they were
        QCOMPARE(p.at(0).pos, QPoint(0, 0));
        QCOMPARE(p.at(1).id, 2);
        QCOMPARE(p.at(1).pos, QPoint(1280, 0));
        QVERIFY(p.at(0).enabled && p.at(1).enabled);
        QVERIFY(p.at(0).primary && !p.at(1).primary);
        QCOMPARE(p.at(1).replicationSource, 0);
    }

    void mirrorThePrimary()
    {
        const QList<Placement> p = arrange(twoScreens(), u"mirror"_s);
        QCOMPARE(p.size(), 2);
        for (const Placement &s : p) {
            QVERIFY(s.enabled);
            QCOMPARE(s.pos, QPoint(0, 0));
            QCOMPARE(s.replicationSource, s.id == 1 ? 0 : 1);
        }
    }

    void oneScreen()
    {
        QList<Placement> p = arrange(twoScreens(), u"only-this"_s);
        QVERIFY(p.at(0).enabled && p.at(0).primary); // the primary
        QVERIFY(!p.at(1).enabled);
        p = arrange(twoScreens(), u"only-other"_s);
        QVERIFY(!p.at(0).enabled);
        QVERIFY(p.at(1).enabled && p.at(1).primary); // made primary
        QVERIFY(arrange(twoScreens(), u"sideways"_s).isEmpty());
        QVERIFY(arrange({twoScreens().first()}, u"extend"_s).isEmpty()); // one screen: nothing to arrange
    }

    void currentLayout()
    {
        QList<Screen> s = twoScreens();
        QCOMPARE(current(s), u"extend"_s);
        s[0].replicationSource = 1;
        QCOMPARE(current(s), u"mirror"_s);
        s[0].replicationSource = 0;
        s[0].enabled = false;
        QCOMPARE(current(s), u"only-this"_s);
        s[0].enabled = true;
        s[1].enabled = false;
        QCOMPARE(current(s), u"only-other"_s);
        QCOMPARE(current({twoScreens().first()}), QString());
    }
};

QTEST_GUILESS_MAIN(DisplayLayoutTest)
#include "displaylayout_test.moc"
