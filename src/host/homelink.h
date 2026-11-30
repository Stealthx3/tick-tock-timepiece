// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The clock's home pie from tick-tock-home (rule 4.2): when org.ticktock.Home
// offers SummonAnchored, tick-tock-home opens its own home pie as the
// anchored, hubless fan at the clock and runs whatever is chosen; The
// Timepiece only asks. Until it does (the method is checked by
// introspection, again whenever the service's owner changes), and whenever
// a call fails, The Timepiece opens its placeholder home menu itself.
//
// PLACEHOLDER (interface not merged yet in tick-tock-home-search): the call
// is taken to be SummonAnchored(int x, int y, string anchor, string screen)
// as proposed, with x, y the fan's apex in global coordinates, anchor the
// edge ("bottom", "top", "left", "right") or corner ("bottom-left", ...) it
// rests on, and screen the screen's name. Another signature counts as
// missing.

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QPointF>

class HomeLink : public QObject
{
    Q_OBJECT
    /// tick-tock-home offers SummonAnchored with the expected signature.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)

public:
    explicit HomeLink(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool available() const
    {
        return m_available;
    }
    /// Where the surface's (0, 0) is on the compositor's global plane, and the screen's name.
    void setScreen(const QPointF &origin, const QString &name);

    /// Asks tick-tock-home for the home pie with its apex at (x, y) in the
    /// surface's coordinates. False when it cannot be asked; a call that
    /// fails later emits summonFailed().
    Q_INVOKABLE bool summon(qreal x, qreal y, const QString &anchor);

public Q_SLOTS:
    void check();

Q_SIGNALS:
    void availableChanged();
    void summonFailed();

private:
    void setAvailable(bool on);

    QDBusConnection m_bus;
    bool m_available = false;
    QPointF m_origin;
    QString m_screen;
};
