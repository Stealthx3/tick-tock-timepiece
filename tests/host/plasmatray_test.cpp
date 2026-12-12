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
QString fixture()
{
    return QFINDTESTDATA("../data/plasma-appletsrc");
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
