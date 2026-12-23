// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The on-screen keyboard (onscreenkeyboard.h) against a stand-in for KWin's
// /VirtualKeyboard and tablet mode on a private session bus
// (dbus-run-session). The stand-in has its own connection, served by this
// thread's event loop; the keyboard only calls asynchronously.

#include "onscreenkeyboard.h"

#include <QDBusConnection>
#include <QTest>

using namespace Qt::StringLiterals;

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
    int forced = 0;
    int mode() const
    {
        return m_mode;
    }
    void setMode(int m)
    {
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
        setActive(true);
    }

Q_SIGNALS:
    void modeChanged();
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

class OnScreenKeyboardTest : public QObject
{
    Q_OBJECT
    FakeVirtualKeyboard keyboard;
    FakeTabletMode tablet;
    QDBusConnection kwin{u"unused"_s};

private Q_SLOTS:
    void initTestCase()
    {
        kwin = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin-standin"_s);
        QVERIFY(kwin.registerObject(u"/VirtualKeyboard"_s, &keyboard, QDBusConnection::ExportAllContents));
        QVERIFY(kwin.registerObject(u"/org/kde/KWin"_s, &tablet, QDBusConnection::ExportAllContents));
    }

    void unavailableWithoutKWin()
    {
        OnScreenKeyboard k;
        QTest::qWait(200);
        QVERIFY(!k.available());
    }

    void showHideAndModes()
    {
        tablet.tabletMode = true;
        QVERIFY(kwin.registerService(u"org.kde.KWin"_s));
        OnScreenKeyboard k;
        QTRY_VERIFY(k.available());
        QTRY_VERIFY(k.tabletMode());
        QCOMPARE(k.mode(), 1);
        QVERIFY(!k.visible());
        // In a text field that takes an input method: shown there.
        k.show();
        QTRY_VERIFY(k.visible());
        QCOMPARE(keyboard.forced, 0);
        k.hide();
        QTRY_VERIFY(!k.visible());
        // An app without input method support: a plain keyboard.
        keyboard.textInput = false;
        Q_EMIT keyboard.modeChanged(); // any change signal makes it read again
        QTest::qWait(200);
        k.show();
        QTRY_COMPARE(keyboard.forced, 1);
        QTRY_VERIFY(k.visible());
        k.setMode(2);
        QTRY_COMPARE(k.mode(), 2);
        // Out of tablet mode.
        Q_EMIT tablet.tabletModeChanged(false);
        QTRY_VERIFY(!k.tabletMode());
        QVERIFY(kwin.unregisterService(u"org.kde.KWin"_s));
        QTRY_VERIFY(!k.available());
    }
};

QTEST_GUILESS_MAIN(OnScreenKeyboardTest)
#include "onscreenkeyboard_test.moc"
