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
//
// Show calls forceActivate(), as Plasma's lock screen button does, once the
// app has the keyboard back from the pie (afterKeyboardLeft()). By KWin
// version:
// - 6.6 runs the keyboard only while `enabled` is on, and tick-tock-input's
//   watcher turns it off while a hardware keyboard is connected: Show turns
//   it on for as long as the keyboard is up. The panel then comes up only
//   where KWin would show it by itself (the last input was touch or pen, or
//   KWin was started with KWIN_IM_SHOW_ALWAYS=1, as the Tick-Tock session
//   starts it); 6.6 has nothing else to set.
// - 6.7 has the same limit and `mode`; mode 2 (any input) passes it: Show
//   sets it for as long as the keyboard is up. The pie's "When it comes by
//   itself" keeps showing the person's own mode meanwhile, and a choice made
//   there stands.
// - 6.8 shows the panel on forceActivate() whatever the mode (KWin commit
//   ebb2ab8d02): nothing is written. Only KWin's version tells 6.7 and 6.8
//   apart (their D-Bus interfaces are the same): it is read once per KWin
//   from org.kde.KWin /KWin supportInformation(), its "KWin version:" line.
// What Show changed is put back once the keyboard is hidden, or after 10 s
// if it never came up; a change someone else made meanwhile is theirs.

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QString>
#include <QVariant>

#include <functional>

class QTimer;

/// The longest Show waits for the pie to give the keyboard back, should
/// nothing ever say so. KWin takes a few ms (docs/status/
/// 2026-12-31-keyboard-show-hover.md): the clock and the status bands, which
/// take the keyboard while the pointer rests on them, leave it alone after
/// Show (Timepiece.qml, runAction).
inline constexpr int keyboardLeftTimeoutMs = 3000;

/// Runs `run` once no window of this program has the keyboard focus: at once
/// if none has it (or there is no GUI), else when the last one loses it, or
/// after `timeoutMs`. Never runs once `context` is gone.
void afterKeyboardLeft(QObject *context, std::function<void()> run, int timeoutMs = keyboardLeftTimeoutMs);

/// Whether this KWin's forceActivate() shows the panel whatever the mode:
/// 6.8 and its betas, by the "KWin version:" line of its supportInformation().
bool forceActivateShowsAlways(const QString &supportInformation);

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
    /// The person's own choice, also while Show has KWin in mode 2.
    int mode() const;
    bool tabletMode() const
    {
        return m_tabletMode;
    }

    /// Shows it once the app has the keyboard back: in the focused text
    /// field, or as a plain keyboard where the app takes no input method.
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
    void bringUp();
    void askVersion();
    void changeForAMoment(const QString &name, const QVariant &value, const QVariant &before);
    void putBack();
    QDBusConnection m_bus;
    bool m_available = false;
    bool m_visible = false;
    bool m_hasMode = false; ///< KWin 6.7 or later.
    int m_kwinMode = 1; ///< `mode` as KWin has it now.
    int m_shownMode = 1;
    bool m_enabled = true; ///< KWin 6.6's `enabled`.
    bool m_versionAsked = false;
    bool m_forceShowsAlways = false; ///< KWin 6.8 or later.
    QString m_restoreName; ///< What Show changed for a moment ("enabled", "mode"), or empty.
    QVariant m_restoreValue;
    bool m_shownSinceChange = false;
    QTimer *m_neverShown = nullptr;
    bool m_tabletMode = false;
    int m_generation = 0;
};
