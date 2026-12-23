// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The keyboard layouts, for the Timepiece's layout glyph and pie (missing
// tools 5, the maintainer approved 2026-12-22): KWin's org.kde.keyboard
// service at /Layouts (org.kde.KeyboardLayouts), the one Plasma's keyboard
// layout applet reads. The glyph shows while more than one layout is set,
// as Plasma's applet does. Unavailable while KWin does not offer it.

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QVariantList>

class KeyboardLayouts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The layouts, in KWin's order: a list of { code, name }. `code` is
    /// what Plasma's applet shows (the display name set for it, else the
    /// layout's short name, "us"); `name` the long one ("English (US)").
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY changed)
    /// The layout in use, as an index into `layouts`, or -1.
    Q_PROPERTY(int current READ current NOTIFY changed)

public:
    explicit KeyboardLayouts(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool available() const
    {
        return m_available;
    }
    QVariantList layouts() const
    {
        return m_layouts;
    }
    int current() const
    {
        return m_current;
    }

    Q_INVOKABLE void setLayout(int index);
    Q_INVOKABLE void next();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void read();
    void onLayoutChanged(uint index);

private:
    QDBusConnection m_bus;
    bool m_available = false;
    QVariantList m_layouts;
    int m_current = -1;
    int m_generation = 0;
};
