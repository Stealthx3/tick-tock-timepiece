// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The on-screen keyboard (onscreenkeyboard.h) against a stand-in for KWin's
// /VirtualKeyboard, its tablet mode and its version on a private session bus
// (dbus-run-session), in the shapes of KWin 6.6, 6.7 and 6.8. The stand-in
// has its own connection, served by this thread's event loop; the keyboard
// only calls asynchronously. With no GUI here, Show does not wait for the
// keyboard focus (that wait: keyboardleft_test.cpp).

#include "onscreenkeyboard.h"

#include <QDBusConnection>
#include <QTest>

using namespace Qt::StringLiterals;

/// KWin 6.7's and 6.8's /VirtualKeyboard: `mode`; forceActivate() brings the
/// panel up after a mouse press only in mode 2 (6.7), or always (6.8).
class FakeVirtualKeyboard : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.VirtualKeyboard")
    Q_PROPERTY(bool available MEMBER available)
    Q_PROPERTY(int mode READ mode WRITE setMode)
    Q_PROPERTY(bool active READ active WRITE setActive)
    Q_PROPERTY(bool visible MEMBER visible)
    Q_PROPERTY(bool activeClientSupportsTextInput MEMBER textInput)

public:
    bool available = true;
    int m_mode = 1;
    bool visible = false;
    bool textInput = true;
    bool forceShowsAlways = false; ///< 6.8
    bool noPanel = false; ///< no keyboard program: nothing ever comes up
    int forced = 0;
    int modeWrites = 0;
    int mode() const
    {
        return m_mode;
    }
    void setMode(int m)
    {
        ++modeWrites;
        m_mode = m;
        Q_EMIT modeChanged();
    }
    bool active() const
    {
        return visible;
    }
    void setActive(bool on)
    {
        visible = on;
        Q_EMIT visibleChanged();
    }

public Q_SLOTS:
    void forceActivate()
    {
        ++forced;
        if (!noPanel && (forceShowsAlways || m_mode == 2)) {
            setActive(true);
        }
    }

Q_SIGNALS:
    void modeChanged();
    void visibleChanged();
    void availableChanged();
};

/// KWin 6.6's: no `mode`; `enabled` runs the keyboard, and forceActivate()
/// brings it up while it is on (KWIN_IM_SHOW_ALWAYS=1, as the Tick-Tock
/// session starts KWin).
class FakeVirtualKeyboard66 : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.VirtualKeyboard")
    Q_PROPERTY(bool available MEMBER available)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled)
    Q_PROPERTY(bool active READ active WRITE setActive)
    Q_PROPERTY(bool visible MEMBER visible)
    Q_PROPERTY(bool activeClientSupportsTextInput MEMBER textInput)

public:
    bool available = true;
    bool m_enabled = false; // tick-tock-input's watcher, a hardware keyboard connected
    bool visible = false;
    bool textInput = true;
    int forced = 0;
    QStringList enabledWrites;
    bool enabled() const
    {
        return m_enabled;
    }
    void setEnabled(bool on)
    {
        enabledWrites << (on ? u"on"_s : u"off"_s);
        m_enabled = on;
        if (!on) {
            setActive(false);
        }
        Q_EMIT enabledChanged();
    }
    bool active() const
    {
        return visible;
    }
    void setActive(bool on)
    {
        if (visible != on) {
            visible = on;
            Q_EMIT visibleChanged();
        }
    }

public Q_SLOTS:
    void forceActivate()
    {
        ++forced;
        if (m_enabled) {
            setActive(true);
        }
    }

Q_SIGNALS:
    void enabledChanged();
    void visibleChanged();
    void availableChanged();
};

class FakeTabletMode : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.TabletModeManager")
    Q_PROPERTY(bool tabletMode MEMBER tabletMode)
public:
    bool tabletMode = false;
Q_SIGNALS:
    void tabletModeChanged(bool on);
};

/// KWin's own interface: its version, in supportInformation().
class FakeKWin : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")
public:
    QString version;
    int asked = 0;
public Q_SLOTS:
    QString supportInformation()
    {
        ++asked;
        return u"KWin Support Information:\n...\n==========================\n\nVersion\n=======\nKWin version: %1\nQt Version: 6.10.0\n"_s.arg(version);
    }
};

class OnScreenKeyboardTest : public QObject
{
    Q_OBJECT
    FakeTabletMode tablet;
    FakeKWin kwinObject;
    QDBusConnection kwin{u"unused"_s};

    /// KWin (the stand-in) with `keyboard` as its /VirtualKeyboard.
    void startKWin(QObject *keyboard)
    {
        QVERIFY(kwin.registerObject(u"/VirtualKeyboard"_s, keyboard, QDBusConnection::ExportAllContents));
        QVERIFY(kwin.registerService(u"org.kde.KWin"_s));
    }
    void stopKWin()
    {
        QVERIFY(kwin.unregisterService(u"org.kde.KWin"_s));
        kwin.unregisterObject(u"/VirtualKeyboard"_s);
    }

private Q_SLOTS:
    void initTestCase()
    {
        kwin = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin-standin"_s);
        QVERIFY(kwin.registerObject(u"/org/kde/KWin"_s, &tablet, QDBusConnection::ExportAllContents));
        QVERIFY(kwin.registerObject(u"/KWin"_s, &kwinObject, QDBusConnection::ExportAllContents));
    }

    void versionLine()
    {
        const auto info = [](const QString &v) {
            return u"Version\n=======\nKWin version: %1\nQt Version: 6.10.0\n"_s.arg(v);
        };
        QVERIFY(!forceActivateShowsAlways(info(u"6.6.7"_s)));
        QVERIFY(!forceActivateShowsAlways(info(u"6.7.6"_s)));
        QVERIFY(forceActivateShowsAlways(info(u"6.7.90"_s))); // 6.8's beta has it
        QVERIFY(forceActivateShowsAlways(info(u"6.8.0"_s)));
        QVERIFY(forceActivateShowsAlways(info(u"6.10.1"_s)));
        QVERIFY(forceActivateShowsAlways(info(u"7.0"_s)));
        QVERIFY(!forceActivateShowsAlways(u"no version here"_s));
    }

    void unavailableWithoutKWin()
    {
        OnScreenKeyboard k;
        QTest::qWait(200);
        QVERIFY(!k.available());
    }

    void tabletModeAndModes()
    {
        FakeVirtualKeyboard keyboard;
        kwinObject.version = u"6.8.0"_s;
        tablet.tabletMode = true;
        startKWin(&keyboard);
        OnScreenKeyboard k;
        QTRY_VERIFY(k.available());
        QTRY_VERIFY(k.tabletMode());
        QCOMPARE(k.mode(), 1);
        QVERIFY(!k.visible());
        k.setMode(2);
        QTRY_COMPARE(k.mode(), 2);
        QTRY_COMPARE(keyboard.m_mode, 2);
        Q_EMIT tablet.tabletModeChanged(false);
        QTRY_VERIFY(!k.tabletMode());
        stopKWin();
        QTRY_VERIFY(!k.available());
        tablet.tabletMode = false;
    }

    // KWin 6.6 with a hardware keyboard: the watcher has `enabled` off. The
    // item stays offered (`available` does not follow `enabled`), Show turns
    // it on before forceActivate() and off again once it is hidden, in a text
    // field and in an app without input method support alike.
    void kwin66()
    {
        FakeVirtualKeyboard66 keyboard;
        kwinObject.asked = 0;
        startKWin(&keyboard);
        OnScreenKeyboard k;
        QTRY_VERIFY(k.available());
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.enabledWrites, QStringList{u"on"_s});
        QCOMPARE(keyboard.forced, 1);
        k.hide();
        QTRY_VERIFY(!k.visible());
        QTRY_COMPARE(keyboard.enabledWrites, (QStringList{u"on"_s, u"off"_s}));
        QVERIFY(k.available());
        keyboard.textInput = false;
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.forced, 2);
        // Hidden by KWin itself (its own hide button): put back as well.
        keyboard.setActive(false);
        QTRY_COMPARE(keyboard.enabledWrites, (QStringList{u"on"_s, u"off"_s, u"on"_s, u"off"_s}));
        // Already on (no hardware keyboard): nothing to turn on or put back.
        keyboard.setEnabled(true);
        keyboard.enabledWrites.clear();
        QTest::qWait(200);
        k.show();
        QTRY_VERIFY(k.visible());
        k.hide();
        QTRY_VERIFY(!k.visible());
        QTest::qWait(200);
        QCOMPARE(keyboard.enabledWrites, QStringList{});
        QCOMPARE(kwinObject.asked, 0); // no mode: the version is not needed
        stopKWin();
    }

    // KWin 6.7: forceActivate() needs mode 2 after a mouse press. Show sets it
    // for as long as the keyboard is up; the pie keeps showing the person's
    // mode, and their choice made meanwhile stands.
    void kwin67()
    {
        FakeVirtualKeyboard keyboard;
        kwinObject.version = u"6.7.6"_s;
        kwinObject.asked = 0;
        startKWin(&keyboard);
        OnScreenKeyboard k;
        QTRY_VERIFY(k.available());
        QTRY_COMPARE(kwinObject.asked, 1);
        QTest::qWait(100);
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.m_mode, 2);
        QCOMPARE(keyboard.forced, 1);
        QTest::qWait(100);
        QCOMPARE(k.mode(), 1); // "When it comes by itself" still says With touch
        k.hide();
        QTRY_VERIFY(!k.visible());
        QTRY_COMPARE(keyboard.m_mode, 1);
        QCOMPARE(k.mode(), 1);
        QCOMPARE(keyboard.modeWrites, 2);
        // The person picks Never while it is up: that stands.
        k.show();
        QTRY_VERIFY(k.visible());
        k.setMode(0);
        QTRY_COMPARE(keyboard.m_mode, 0);
        QTRY_COMPARE(k.mode(), 0);
        k.hide();
        QTRY_VERIFY(!k.visible());
        QTest::qWait(200);
        QCOMPARE(keyboard.m_mode, 0);
        QCOMPARE(k.mode(), 0);
        // Changed elsewhere while it is up (the watcher, System Settings):
        // theirs too.
        keyboard.m_mode = 1;
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.m_mode, 2);
        keyboard.setMode(1);
        QTest::qWait(200);
        keyboard.setActive(false);
        QTRY_VERIFY(!k.visible());
        QTest::qWait(200);
        QCOMPARE(keyboard.m_mode, 1);
        // Already in mode 2: nothing written.
        keyboard.setMode(2);
        const int writes = keyboard.modeWrites;
        QTest::qWait(200);
        k.show();
        QTRY_VERIFY(k.visible());
        k.hide();
        QTRY_VERIFY(!k.visible());
        QTest::qWait(200);
        QCOMPARE(keyboard.modeWrites, writes);
        stopKWin();
    }

    // KWin 6.7: the keyboard never comes up (no keyboard program): the mode
    // is put back after 10 s.
    void kwin67NeverShown()
    {
        FakeVirtualKeyboard keyboard;
        kwinObject.version = u"6.7.6"_s;
        startKWin(&keyboard);
        OnScreenKeyboard k;
        QTRY_VERIFY(k.available());
        QTest::qWait(200);
        keyboard.noPanel = true;
        k.show();
        QTRY_COMPARE(keyboard.m_mode, 2);
        QCOMPARE(keyboard.forced, 1);
        QVERIFY(!k.visible());
        QTest::qWait(1000);
        QCOMPARE(keyboard.m_mode, 2); // not before the 10 s
        QTRY_COMPARE_WITH_TIMEOUT(keyboard.m_mode, 1, 12000);
        QCOMPARE(k.mode(), 1);
        stopKWin();
    }

    // KWin 6.8: forceActivate() is enough; `mode` is never written.
    void kwin68()
    {
        FakeVirtualKeyboard keyboard;
        keyboard.forceShowsAlways = true;
        kwinObject.version = u"6.8.0"_s;
        kwinObject.asked = 0;
        startKWin(&keyboard);
        OnScreenKeyboard k;
        QTRY_VERIFY(k.available());
        QTRY_COMPARE(kwinObject.asked, 1);
        QTest::qWait(100);
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.forced, 1);
        k.hide();
        QTRY_VERIFY(!k.visible());
        keyboard.textInput = false;
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.forced, 2);
        QCOMPARE(keyboard.modeWrites, 0);
        QCOMPARE(keyboard.m_mode, 1);
        stopKWin();
    }
};

QTEST_GUILESS_MAIN(OnScreenKeyboardTest)
#include "onscreenkeyboard_test.moc"
