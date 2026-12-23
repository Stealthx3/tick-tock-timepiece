// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The on-screen keyboard, for its glyph and pie (missing tools 13, the
// maintainer approved 2026-12-22): KWin's /VirtualKeyboard
// (org.kde.kwin.VirtualKeyboard), the one Plasma's On-Screen Keyboard applet
// turns, and KWin's tablet mode (/org/kde/KWin,
// org.kde.KWin.TabletModeManager). The glyph shows in tablet mode, or while
// the keyboard is up: the way to type on a touch-only machine, the Steam
// Deck in desktop mode among them.

#pragma once

#include <QDBusConnection>
#include <QObject>

class OnScreenKeyboard : public QObject
{
    Q_OBJECT
    /// An on-screen keyboard is set up (KWin has one to show).
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// It is up now.
    Q_PROPERTY(bool visible READ visible NOTIFY changed)
    /// When it comes up by itself: 0 never, 1 for touch and pen (not the
    /// mouse), 2 for any input (KWin's VirtualKeyboardVisibility).
    Q_PROPERTY(int mode READ mode NOTIFY changed)
    /// KWin is in tablet mode.
    Q_PROPERTY(bool tabletMode READ tabletMode NOTIFY changed)

public:
    explicit OnScreenKeyboard(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool available() const
    {
        return m_available;
    }
    bool visible() const
    {
        return m_visible;
    }
    int mode() const
    {
        return m_mode;
    }
    bool tabletMode() const
    {
        return m_tabletMode;
    }

    /// Shows it, as Plasma's applet does: in the focused text field, or as a
    /// plain keyboard where the app takes no input method.
    Q_INVOKABLE void show();
    Q_INVOKABLE void hide();
    Q_INVOKABLE void setMode(int mode);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void read();
    void onTabletMode(bool on);

private:
    void set(const QString &name, const QVariant &value);
    QDBusConnection m_bus;
    bool m_available = false;
    bool m_visible = false;
    bool m_textInput = false;
    int m_mode = 1;
    bool m_tabletMode = false;
    int m_generation = 0;
};
