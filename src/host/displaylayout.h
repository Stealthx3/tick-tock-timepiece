// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The screens' layout and rotation lock, for the Display list that holding
// Brightness opens (missing tools 14, the maintainer approved 2026-12-22):
// Extend, Mirror, This screen only and Other screen only, as Plasma's
// Meta+P and its display configuration applet offer them, and rotation lock
// on a convertible's built-in screen. Through libkscreen, Plasma's own
// library, as System Settings' Display page does it.

#pragma once

#include <QList>
#include <QObject>
#include <QPoint>
#include <QSize>
#include <QString>

namespace Displays
{
/// A connected screen as the layout sees it.
struct Screen {
    int id = 0;
    bool primary = false;
    bool enabled = true;
    QSize logical; // its size on the desktop (scale and rotation applied)
    QPoint pos;
    int replicationSource = 0;
};
/// What a screen becomes.
struct Placement {
    int id = 0;
    bool enabled = true;
    QPoint pos;
    int replicationSource = 0;
    bool primary = false;
};
/// The layout `mode` asks for: "extend" (side by side, in their order
/// left to right), "mirror" (every screen shows the primary's),
/// "only-this" (the primary alone) or "only-other" (the first other screen
/// alone, made primary). Empty for an unknown mode or one screen.
QList<Placement> arrange(QList<Screen> screens, const QString &mode);
/// Which of those the screens are in now, or "" for none of them.
QString current(const QList<Screen> &screens);
}

class DisplayLayout : public QObject
{
    Q_OBJECT
    /// Read from KScreen.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The connected screens.
    Q_PROPERTY(int screens READ screens NOTIFY changed)
    /// "extend", "mirror", "only-this", "only-other" or "".
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    /// The built-in screen can turn by itself (an orientation sensor).
    Q_PROPERTY(bool canRotate READ canRotate NOTIFY changed)
    /// It is kept from turning.
    Q_PROPERTY(bool rotationLocked READ rotationLocked NOTIFY changed)

public:
    explicit DisplayLayout(QObject *parent = nullptr);
    ~DisplayLayout() override;

    bool available() const
    {
        return m_available;
    }
    int screens() const
    {
        return m_screens;
    }
    QString mode() const
    {
        return m_mode;
    }
    bool canRotate() const
    {
        return m_canRotate;
    }
    bool rotationLocked() const
    {
        return m_rotationLocked;
    }

    Q_INVOKABLE void setMode(const QString &mode);
    Q_INVOKABLE void setRotationLocked(bool locked);

Q_SIGNALS:
    void changed();

private:
    struct Private;
    void read();
    void apply();
    Private *d;
    bool m_available = false;
    int m_screens = 0;
    QString m_mode;
    bool m_canRotate = false;
    bool m_rotationLocked = false;
};
