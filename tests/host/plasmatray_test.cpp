// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plasma's system tray settings, read from its appletsrc and followed live
// (the maintainer, 2026-12-12).

#include "plasmatray.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
/// Plasma 6.5 and before: the system tray's own containment.
QString fixture()
{
    return QFINDTESTDATA("../data/plasma-appletsrc");
}

/// Plasma 6.6 (the maintainer's workstation, 2026-12-13): the lists in the
/// system tray applet in the panel, no system tray containment.
QString appletFixture()
{
    return QFINDTESTDATA("../data/plasma-appletsrc-applet");
}

/// Writes `text` to `path` the way KConfig does: a new file renamed over it.
void replace(const QString &path, const QByteArray &text)
{
    QFile f(path + u".new"_s);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(text);
    f.close();
    QFile::remove(path);
    QVERIFY(QFile::rename(path + u".new"_s, path));
}
} // namespace

class PlasmaTrayTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsTheSystemTrayContainment()
    {
        const QVariantMap p = PlasmaTray::read(fixture());
        QCOMPARE(p.value(u"showAll"_s).toBool(), false);
        QCOMPARE(p.value(u"shown"_s).toStringList(),
                 (QStringList{u"discord_status_icon_1"_s, u"KeePassXC"_s, u"KTailctl"_s, u"Nextcloud"_s}));
        QCOMPARE(p.value(u"hidden"_s).toStringList(),
                 (QStringList{u"AppRun.wrapped"_s, u"Claude_status_icon_1"_s, u"CoolerControl"_s, u"spotify-client"_s}));
        // The panel's applet names the containment (SystrayContainmentId)
        // and has no lists of its own.
        QCOMPARE(p.value(u"sources"_s).toStringList().join(u", "_s), u"containment 8"_s);
    }

    void readsTheSystemTrayApplet()
    {
        const QVariantMap p = PlasmaTray::read(appletFixture());
        QCOMPARE(p.value(u"showAll"_s).toBool(), false);
        QCOMPARE(p.value(u"shown"_s).toStringList(),
                 (QStringList{u"discord_status_icon_1"_s, u"KeePassXC"_s, u"KTailctl"_s, u"Nextcloud"_s}));
        QCOMPARE(p.value(u"hidden"_s).toStringList(),
                 (QStringList{u"AppRun.wrapped"_s, u"Claude_status_icon_1"_s, u"CoolerControl"_s, u"spotify-client"_s}));
        QCOMPARE(p.value(u"sources"_s).toStringList().join(u", "_s), u"applet 370"_s);
    }

    void appletLayouts()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"appletsrc"_s);
        // An applet never configured: a tray, with Plasma's rule for all.
        replace(path, "[Containments][5]\nplugin=org.kde.panel\n\n[Containments][5][Applets][6]\nplugin=org.kde.plasma.systemtray\n");
        QVariantMap p = PlasmaTray::read(path);
        QCOMPARE(p.value(u"sources"_s).toStringList().join(u", "_s), u"applet 6"_s);
        QCOMPARE(p.value(u"shown"_s).toStringList(), QStringList{});
        // An applet naming a containment that keeps the lists, whatever
        // that containment's plugin: followed.
        replace(path,
                "[Containments][5]\nplugin=org.kde.panel\n\n[Containments][5][Applets][6]\nplugin=org.kde.plasma.systemtray\n\n"
                "[Containments][5][Applets][6][Configuration]\nSystrayContainmentId=12\n\n"
                "[Containments][12]\nformfactor=2\n\n[Containments][12][General]\nshownItems=B\nhiddenItems=C\n");
        p = PlasmaTray::read(path);
        QCOMPARE(p.value(u"sources"_s).toStringList().join(u", "_s), u"containment 12"_s);
        QCOMPARE(p.value(u"shown"_s).toStringList(), QStringList{u"B"_s});
        QCOMPARE(p.value(u"hidden"_s).toStringList(), QStringList{u"C"_s});
        // Both layouts in one file (two panels), combined by number.
        replace(path,
                "[Containments][3]\nplugin=org.kde.plasma.private.systemtray\n\n[Containments][3][General]\nshownItems=A\n\n"
                "[Containments][365]\nplugin=org.kde.panel\n\n[Containments][365][Applets][370]\nplugin=org.kde.plasma.systemtray\n\n"
                "[Containments][365][Applets][370][General]\nshownItems=D,A\nshowAllItems=true\n");
        p = PlasmaTray::read(path);
        QCOMPARE(p.value(u"sources"_s).toStringList().join(u", "_s), u"containment 3, applet 370"_s);
        QCOMPARE(p.value(u"shown"_s).toStringList(), (QStringList{u"A"_s, u"D"_s}));
        QVERIFY(p.value(u"showAll"_s).toBool());
        // Another applet only: no tray.
        replace(path, "[Containments][5]\nplugin=org.kde.panel\n\n[Containments][5][Applets][6]\nplugin=org.kde.plasma.kickoff\n");
        QCOMPARE(PlasmaTray::read(path), QVariantMap{});
    }

    void noneWithoutPlasma()
    {
        QTemporaryDir dir;
        // No file: nothing (the caller keeps its default).
        QCOMPARE(PlasmaTray::read(dir.filePath(u"plasma-org.kde.plasma.desktop-appletsrc"_s)), QVariantMap{});
        // A file with no system tray containment: nothing either.
        const QString path = dir.filePath(u"appletsrc"_s);
        replace(path, "[Containments][1]\nplugin=org.kde.panel\n\n[Containments][1][General]\nshownItems=KeePassXC\n");
        QCOMPARE(PlasmaTray::read(path), QVariantMap{});
        // A system tray with no settings of its own: present, empty lists.
        replace(path, "[Containments][4]\nplugin=org.kde.plasma.private.systemtray\n");
        const QVariantMap p = PlasmaTray::read(path);
        QVERIFY(!p.isEmpty());
        QCOMPARE(p.value(u"shown"_s).toStringList(), QStringList{});
    }

    void severalTraysCombine()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"appletsrc"_s);
        replace(path,
                "[Containments][4]\nplugin=org.kde.plasma.private.systemtray\n\n[Containments][4][General]\nshownItems=A\nhiddenItems=B\n\n"
                "[Containments][7]\nplugin=org.kde.plasma.private.systemtray\n\n[Containments][7][General]\nshownItems=C,A\nshowAllItems=true\n\n"
                "[Containments][12]\nplugin=org.kde.plasma.private.systemtray\n\n[Containments][12][General]\nshownItems=D,C\n");
        const QVariantMap p = PlasmaTray::read(path);
        // Taken by containment number (4, 7, 12), whatever order KConfig
        // lists the groups in: 12 sorts after 7, not before 4.
        QCOMPARE(p.value(u"shown"_s).toStringList(), (QStringList{u"A"_s, u"C"_s, u"D"_s}));
        QCOMPARE(p.value(u"hidden"_s).toStringList(), QStringList{u"B"_s});
        QVERIFY(p.value(u"showAll"_s).toBool());
    }

    // Read live: a change Plasma writes (a rename over the file) carries
    // over, and so does a file that appears later.
    void followsChanges()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"plasma-org.kde.plasma.desktop-appletsrc"_s);
        PlasmaTray tray(path);
        QCOMPARE(tray.settings(), QVariantMap{});
        QSignalSpy changed(&tray, &PlasmaTray::changed);
        QFile f(fixture());
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        replace(path, text);
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(tray.settings().value(u"shown"_s).toStringList().size(), 4);
        // Plasma's "show all" on, written as Plasma writes it.
        replace(path, QByteArray(text).replace("[Containments][8][General]\n", "[Containments][8][General]\nshowAllItems=true\n"));
        QTRY_COMPARE(changed.size(), 2);
        QVERIFY(tray.settings().value(u"showAll"_s).toBool());
        // Written again with nothing changed: no signal.
        replace(path, QByteArray(text).replace("[Containments][8][General]\n", "[Containments][8][General]\nshowAllItems=true\n"));
        QTest::qWait(600);
        QCOMPARE(changed.size(), 2);
        // KeePassXC moved to hidden in Plasma.
        replace(path, QByteArray(text).replace("discord_status_icon_1,KeePassXC,", "discord_status_icon_1,").replace("hiddenItems=", "hiddenItems=KeePassXC,"));
        QTRY_COMPARE(changed.size(), 3);
        QVERIFY(!tray.settings().value(u"shown"_s).toStringList().contains(u"KeePassXC"_s));
        QVERIFY(tray.settings().value(u"hidden"_s).toStringList().contains(u"KeePassXC"_s));
    }
};

QTEST_GUILESS_MAIN(PlasmaTrayTest)
#include "plasmatray_test.moc"
