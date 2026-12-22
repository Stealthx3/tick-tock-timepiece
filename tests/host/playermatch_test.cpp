// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which window an MPRIS player plays in (playermatch.h): the maintainer's
// Flatpak player that never slivered (2026-12-13), whose bus name belongs to
// its xdg-dbus-proxy, not to the window's process.

#include "playermatch.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
const QString flatpakId = u"io.github.example.FakePlayer"_s;

void write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(text);
}
} // namespace

class PlayerMatchTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void flatpakFromTheCgroup()
    {
        QTemporaryDir proc;
        // The proxy (a host process) and the app (in the sandbox) share the
        // instance's scope.
        write(proc.filePath(u"100/cgroup"_s),
              "0::/user.slice/app.slice/app-flatpak-io.github.example.FakePlayer-2300590.scope\n");
        const FlatpakInstance f = flatpakOf(100, proc.path());
        QCOMPARE(f.app, flatpakId);
        QCOMPARE(f.instance, u"2300590"_s);
        // A dash in the app id is kept.
        write(proc.filePath(u"101/cgroup"_s), "0::/user.slice/app.slice/app-flatpak-org.example.some-app-77.scope\n");
        QCOMPARE(flatpakOf(101, proc.path()).app, u"org.example.some-app"_s);
        // An ordinary process: none.
        write(proc.filePath(u"102/cgroup"_s), "0::/user.slice/app.slice/app-org.kde.konsole-1234.scope\n");
        QCOMPARE(flatpakOf(102, proc.path()).app, QString());
        QCOMPARE(flatpakOf(0, proc.path()).app, QString());
        QCOMPARE(flatpakOf(999, proc.path()).app, QString());
    }

    void flatpakFromItsInfo()
    {
        QTemporaryDir proc;
        write(proc.filePath(u"200/cgroup"_s), "0::/user.slice/somewhere-else.scope\n");
        write(proc.filePath(u"200/root/.flatpak-info"_s), "[Application]\nname=io.github.example.FakePlayer\nruntime=runtime/org.kde.Platform/x86_64/6.8\n\n[Instance]\ninstance-id=2300590\n");
        const FlatpakInstance f = flatpakOf(200, proc.path());
        QCOMPARE(f.app, flatpakId);
        QCOMPARE(f.instance, u"2300590"_s);
    }

    void processNames()
    {
        QTemporaryDir proc;
        write(proc.filePath(u"bin/icefin-player"_s), "");
        QDir().mkpath(proc.filePath(u"300"_s));
        QVERIFY(QFile::link(proc.filePath(u"bin/icefin-player"_s), proc.filePath(u"300/exe"_s)));
        QCOMPARE(processNameOf(300, proc.path()), u"icefin-player"_s);
        // No readable exe: its comm.
        write(proc.filePath(u"301/comm"_s), "fake-player\n");
        QCOMPARE(processNameOf(301, proc.path()), u"fake-player"_s);
        QCOMPARE(processNameOf(0, proc.path()), QString());
    }

    void launcherDesktopIds()
    {
        QCOMPARE(desktopIdOfLauncher(u"applications:io.github.example.FakePlayer.desktop"_s), flatpakId);
        QCOMPARE(desktopIdOfLauncher(u"file:///var/lib/flatpak/exports/share/applications/io.github.example.FakePlayer.desktop"_s), flatpakId);
        QCOMPARE(desktopIdOfLauncher(u"applications:org.kde.dolphin.desktop?iconData=x"_s), u"org.kde.dolphin"_s);
        QCOMPARE(desktopIdOfLauncher(QString()), QString());
        QCOMPARE(desktopIdOfLauncher(u"preferred://browser"_s), QString());
        QCOMPARE(normalizedAppId(u"IO.Github.Example.FakePlayer.desktop"_s), u"io.github.example.fakeplayer"_s);
    }

    void rules_data()
    {
        QTest::addColumn<QString>("bus");
        QTest::addColumn<uint>("playerPid");
        QTest::addColumn<QString>("entry");
        QTest::addColumn<QString>("playerFlatpak");
        QTest::addColumn<QString>("playerInstance");
        QTest::addColumn<uint>("windowPid");
        QTest::addColumn<QString>("appId");
        QTest::addColumn<QString>("desktopId");
        QTest::addColumn<QString>("appName");
        QTest::addColumn<QString>("windowFlatpak");
        QTest::addColumn<QString>("windowInstance");
        QTest::addColumn<QString>("process");
        QTest::addColumn<QString>("rule");

        const QString bus = u"org.mpris.MediaPlayer2.FakePlayer.profile_61651c69"_s;
        // The player in the window's own process.
        QTest::newRow("same process") << u"org.mpris.MediaPlayer2.vlc"_s << 42u << u"vlc"_s << QString() << QString() << 42u << u"org.videolan.vlc"_s
                                      << QString() << u"VLC"_s << QString() << QString() << QString() << u"pid"_s;
        // The maintainer's case: the proxy owns the name, the window's
        // app_id is the binary's name, both in one Flatpak instance.
        QTest::newRow("flatpak instance") << bus << 100u << flatpakId << flatpakId << u"2300590"_s << 200u << u"fake-player"_s << QString()
                                          << u"fake-player"_s << flatpakId << u"2300590"_s << QString() << u"flatpak instance"_s;
        // The DesktopEntry is the window's desktop id, its app_id differs,
        // and the owner is another process.
        QTest::newRow("desktop entry, by app id") << bus << 100u << flatpakId << QString() << QString() << 200u << flatpakId << QString()
                                                  << u"Fake Player"_s << QString() << QString() << QString() << u"desktop entry"_s;
        QTest::newRow("desktop entry, by launcher") << bus << 100u << (flatpakId + u".desktop"_s) << QString() << QString() << 200u << u"fake-player"_s
                                                    << flatpakId.toUpper() << QString() << QString() << QString() << QString() << u"desktop entry"_s;
        QTest::newRow("desktop entry, by the window's flatpak") << bus << 100u << flatpakId << QString() << QString() << 200u << u"fake-player"_s
                                                                << QString() << QString() << flatpakId << u"9"_s << QString() << u"desktop entry"_s;
        // No DesktopEntry, but the proxy is the app's.
        QTest::newRow("flatpak app") << bus << 100u << QString() << flatpakId << u"1"_s << 200u << flatpakId << QString() << QString() << QString()
                                     << QString() << QString() << u"flatpak app"_s;
        // Nothing else: the bus name's stem against the app name.
        QTest::newRow("bus name") << bus << 100u << u"something-else"_s << QString() << QString() << 200u << u"fake-player"_s << QString()
                                  << QString() << QString() << QString() << QString() << u"bus name"_s;
        QTest::newRow("bus name, last part") << u"org.mpris.MediaPlayer2.FakePlayer"_s << 100u << QString() << QString() << QString() << 200u
                                             << flatpakId << QString() << QString() << QString() << QString() << QString() << u"bus name"_s;
        // The window's program is named like the bus name's stem, its app id
        // is something else (libtaskmanager could not resolve it).
        QTest::newRow("bus name, program") << bus << 100u << QString() << QString() << QString() << 200u << u"org.unresolved.Thing"_s
                                           << QString() << QString() << QString() << QString() << u"fake-player"_s << u"bus name"_s;
        // Not this window.
        QTest::newRow("another app") << bus << 100u << flatpakId << flatpakId << u"2300590"_s << 300u << u"org.kde.konsole"_s
                                     << u"org.kde.konsole"_s << u"Konsole"_s << QString() << QString() << QString() << QString();
        QTest::newRow("another instance of another app") << bus << 100u << flatpakId << flatpakId << u"2300590"_s << 300u << u"org.other.App"_s
                                                         << QString() << QString() << u"org.other.App"_s << u"2300590"_s << QString() << QString();
        QTest::newRow("no stem") << u"org.mpris.MediaPlayer2.ab"_s << 100u << QString() << QString() << QString() << 300u << u"ab"_s << QString()
                                 << QString() << QString() << QString() << QString() << QString();
    }
    void rules()
    {
        QFETCH(QString, bus);
        QFETCH(uint, playerPid);
        QFETCH(QString, entry);
        QFETCH(QString, playerFlatpak);
        QFETCH(QString, playerInstance);
        QFETCH(uint, windowPid);
        QFETCH(QString, appId);
        QFETCH(QString, desktopId);
        QFETCH(QString, appName);
        QFETCH(QString, windowFlatpak);
        QFETCH(QString, windowInstance);
        QFETCH(QString, process);
        QFETCH(QString, rule);
        const PlayerIdentity player{bus, playerPid, entry, {playerFlatpak, playerInstance}};
        const WindowIdentity window{windowPid, appId, desktopId, appName, {windowFlatpak, windowInstance}, process};
        QCOMPARE(playerMatch(player, window), rule);
    }

    // Plasma 6.9's libtaskmanager leaves a Wayland window whose app_id is
    // only its desktop file's StartupWMClass unresolved: the window keeps the
    // raw app_id, and the player's own desktop file says it is the same app.
    void desktopEntryByStartupWmClass()
    {
        const QString bus = u"org.mpris.MediaPlayer2.FakePlayer.instance_7"_s;
        const WindowIdentity window{200, u"fake-player-window"_s, QString(), QString(), {}, u"timepiece-test-window"_s};
        QCOMPARE(playerMatch({bus, 100, u"org.ticktock.FakePlayer"_s, {}, u"Fake-Player-Window"_s}, window), u"desktop entry"_s);
        // Without the class, nothing else here matches.
        QCOMPARE(playerMatch({bus, 100, u"org.ticktock.FakePlayer"_s, {}, QString()}, window), QString());
        // Another app's class does not match.
        QCOMPARE(playerMatch({bus, 100, u"org.ticktock.FakePlayer"_s, {}, u"other-window"_s}, window), QString());
    }

    void startupWmClassReading()
    {
        QTemporaryDir user;
        QTemporaryDir system;
        write(system.filePath(u"org.ticktock.FakePlayer.desktop"_s),
              "[Desktop Entry]\nType=Application\nName=Fake Player\nStartupWMClass = fake-player-window\n");
        write(system.filePath(u"org.ticktock.NoClass.desktop"_s), "[Desktop Entry]\nType=Application\nName=No Class\n");
        write(system.filePath(u"org.ticktock.ActionOnly.desktop"_s),
              "[Desktop Entry]\nType=Application\n\n[Desktop Action New]\nStartupWMClass=not-this\n");
        const QStringList dirs{user.path(), system.path()};
        QCOMPARE(startupWmClassOf(u"org.ticktock.FakePlayer"_s, dirs), u"fake-player-window"_s);
        QCOMPARE(startupWmClassOf(u"org.ticktock.FakePlayer.desktop"_s, dirs), u"fake-player-window"_s);
        QCOMPARE(startupWmClassOf(u"org.ticktock.NoClass"_s, dirs), QString());
        QCOMPARE(startupWmClassOf(u"org.ticktock.ActionOnly"_s, dirs), QString());
        QCOMPARE(startupWmClassOf(u"org.ticktock.Missing"_s, dirs), QString());
        QCOMPARE(startupWmClassOf(QString(), dirs), QString());
        QCOMPARE(startupWmClassOf(u"../org.ticktock.FakePlayer"_s, dirs), QString());
        // The first folder that has the file wins, as for desktop files.
        write(user.filePath(u"org.ticktock.FakePlayer.desktop"_s), "[Desktop Entry]\nType=Application\nName=Mine\n");
        QCOMPARE(startupWmClassOf(u"org.ticktock.FakePlayer"_s, dirs), QString());
    }
};

QTEST_GUILESS_MAIN(PlayerMatchTest)
#include "playermatch_test.moc"
