// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// How Plasma writes the time, read from its files and followed live (the
// maintainer, 2026-12-16).

#include "plasmatime.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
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
QByteArray clock(const char *containment, const char *applet, const char *use24)
{
    const QByteArray at = QByteArray("[Containments][") + containment + "][Applets][" + applet + "]";
    QByteArray out = at + "\nplugin=org.kde.plasma.digitalclock\n\n";
    if (*use24) {
        out += at + "[Configuration][Appearance]\nuse24hFormat=" + use24 + "\n\n";
    }
    return out;
}
} // namespace

class PlasmaTimeTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        for (const char *v : {"LC_ALL", "LC_TIME", "LANG"}) {
            qunsetenv(v);
        }
        m_dir = std::make_unique<QTemporaryDir>();
        qputenv("XDG_CONFIG_HOME", m_dir->path().toUtf8());
        qputenv("XDG_CONFIG_DIRS", m_dir->filePath(u"none"_s).toUtf8());
    }

    void clocksOwnChoice()
    {
        const QString path = m_dir->filePath(u"appletsrc"_s);
        QCOMPARE(PlasmaTime::clockChoice(path), u"region"_s); // no file
        const auto is = [&](const QByteArray &text, const QString &choice) {
            replace(path, text);
            QCOMPARE(PlasmaTime::clockChoice(path), choice);
        };
        is("[Containments][2]\nplugin=org.kde.panel\n", u"region"_s);
        is(clock("2", "20", ""), u"region"_s);
        is(clock("2", "20", "0"), u"12"_s);
        is(clock("2", "20", "1"), u"region"_s);
        is(clock("2", "20", "2"), u"24"_s);
        // Several clocks: the first with a choice, by number (9 before 10).
        is(clock("10", "3", "2") + clock("9", "40", "0"), u"12"_s);
        is(clock("2", "10", "0") + clock("2", "9", "2"), u"24"_s);
        is(clock("2", "9", "1") + clock("2", "10", "0"), u"12"_s);
        // Another applet's setting is not a clock's.
        is("[Containments][2][Applets][3]\nplugin=org.kde.plasma.other\n\n[Containments][2][Applets][3][Configuration][Appearance]\nuse24hFormat=0\n", u"region"_s);
    }

    void calendarPlugins()
    {
        // The Calendar slice's holidays and events: what a digital clock shows.
        const QString path = m_dir->filePath(u"appletsrc"_s);
        QVERIFY(!PlasmaTime::calendarPlugins(path)); // no file
        const auto plugins = [](const char *containment, const char *applet, const char *list) -> QByteArray {
            const QByteArray at = QByteArray("[Containments][") + containment + "][Applets][" + applet + "]";
            return at + "\nplugin=org.kde.plasma.digitalclock\n\n" + at + "[Configuration][General]\nenabledCalendarPlugins=" + list + "\n\n";
        };
        replace(path, clock("2", "20", "2"));
        QVERIFY(!PlasmaTime::calendarPlugins(path)); // a clock that never chose
        replace(path, plugins("2", "20", "holidaysevents,pimevents"));
        QCOMPARE(PlasmaTime::calendarPlugins(path), std::optional(QStringList{u"holidaysevents"_s, u"pimevents"_s}));
        replace(path, plugins("2", "20", ""));
        QCOMPARE(PlasmaTime::calendarPlugins(path), std::optional(QStringList{})); // it shows none
        // Plasma 5 wrote the plugins' files.
        replace(path, plugins("2", "20", "/usr/lib/qt5/plugins/plasmacalendarplugins/holidaysevents.so"));
        QCOMPARE(PlasmaTime::calendarPlugins(path), std::optional(QStringList{u"holidaysevents"_s}));
        // Several clocks: the first with the entry, by number.
        replace(path, plugins("10", "3", "pimevents") + plugins("9", "40", "holidaysevents"));
        QCOMPARE(PlasmaTime::calendarPlugins(path), std::optional(QStringList{u"holidaysevents"_s}));
        // Another applet's setting is not a clock's.
        replace(path, "[Containments][2][Applets][3]\nplugin=org.kde.plasma.other\n\n[Containments][2][Applets][3][Configuration][General]\nenabledCalendarPlugins=pimevents\n");
        QVERIFY(!PlasmaTime::calendarPlugins(path));
    }

    void regionName()
    {
        using Map = QMap<QString, QString>;
        const Map env{{u"LANG"_s, u"en_US.UTF-8"_s}, {u"LC_TIME"_s, u"en_GB.UTF-8"_s}};
        QCOMPARE(PlasmaTime::regionName({}, {}), QString());
        QCOMPARE(PlasmaTime::regionName({}, env), u"en_GB.UTF-8"_s);
        QCOMPARE(PlasmaTime::regionName({{u"LC_TIME"_s, u"de_DE.UTF-8"_s}}, env), u"de_DE.UTF-8"_s);
        QCOMPARE(PlasmaTime::regionName({{u"LANG"_s, u"fr_FR.UTF-8"_s}}, {{u"LANG"_s, u"en_US.UTF-8"_s}}), u"fr_FR.UTF-8"_s);
    }

    void followsChanges()
    {
        // As at login: Plasma has exported its file's LC_TIME.
        const QString region = m_dir->filePath(u"plasma-localerc"_s), applets = m_dir->filePath(u"plasma-org.kde.plasma.desktop-appletsrc"_s);
        replace(region, "[Formats]\nLANG=en_US.UTF-8\nLC_TIME=de_DE.UTF-8\n");
        qputenv("LANG", "en_US.UTF-8");
        qputenv("LC_TIME", "de_DE.UTF-8");
        PlasmaTime time;
        QCOMPARE(time.choice(), u"region"_s);
        QCOMPARE(time.locale().language(), QLocale::German);
        QSignalSpy changed(&time, &PlasmaTime::changed);
        // Back to "inherit the language": not the environment's old word.
        replace(region, "[Formats]\nLANG=en_US.UTF-8\n");
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(time.locale(), QLocale(QLocale::English, QLocale::UnitedStates));
        // The digital clock's file appears later, then changes.
        replace(applets, clock("2", "20", "2"));
        QTRY_COMPARE(changed.size(), 2);
        QCOMPARE(time.choice(), u"24"_s);
        replace(applets, clock("2", "20", "0"));
        QTRY_COMPARE(changed.size(), 3);
        QCOMPARE(time.choice(), u"12"_s);
        // Something else in it: no signal.
        replace(applets, clock("2", "20", "0") + "[Containments][2][General]\nx=1\n");
        QTest::qWait(600);
        QCOMPARE(changed.size(), 3);
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
};

QTEST_GUILESS_MAIN(PlasmaTimeTest)
#include "plasmatime_test.moc"
