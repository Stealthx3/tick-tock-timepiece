// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The clock's home pie from tick-tock-home (rule 4.2; integration decision
// 42), through org.ticktock.Home at /Home (tick-tock-home-search#6), in this
// order of preference:
//
//  1. Menu() -> s and Activate(s path) -> b: The Timepiece draws the home
//     menu itself, as the clock's fan, so a press-drag-release stroke works,
//     and asks tick-tock-home to run the chosen leaf. Menu() is read at each
//     summon (there is no change signal).
//     With setShowsMusic(), HostMenu() -> s and ActivateStaying(s path) -> s
//     instead, where tick-tock-home has them: the same menu with the music
//     control in it, and with actions that leave the fan open until home says
//     how they went; MenuItemChanged(s path, s item) is then a slice that
//     changed meanwhile (homemusic.h).
//  2. SummonAnchoredKeyed(int x, int y, string anchor, string screen, string
//     zoomKey) when tick-tock-home offers it (tick-tock-home-search#16), with
//     the zoom key "timepiece/home", so the home fan from the clock remembers
//     its own zoom; otherwise SummonAnchored(int x, int y, string anchor,
//     string screen): tick-tock-
//     home opens its own home pie as the anchored, hubless fan and runs what
//     is chosen. x, y: the fan's apex in global logical coordinates; anchor:
//     the direction the fan opens ("top", "bottom", "left", "right", or a
//     diagonal such as "top-right"); screen: the screen's name. An unknown
//     anchor or screen gets InvalidArgs and opens nothing.
//  3. Neither: The Timepiece's placeholder home menu.
//
// Each method is found by introspection with its exact signature, again
// whenever the service's owner changes, and again shortly while a home that is
// there does not answer; a call that fails counts as failed
// (and a missing method or service as no longer offered).

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QPointF>

class HomeLink : public QObject
{
    Q_OBJECT
    /// tick-tock-home offers SummonAnchored with the expected signature.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    /// tick-tock-home offers Menu and Activate (decision 42).
    Q_PROPERTY(bool menuAvailable READ menuAvailable NOTIFY availableChanged)

public:
    explicit HomeLink(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool available() const
    {
        return m_available;
    }
    bool menuAvailable() const
    {
        return m_menuAvailable;
    }
    /// tick-tock-home has HostMenu and ActivateStaying.
    bool hostMenuAvailable() const
    {
        return m_hostMenuAvailable;
    }
    /// The fan can show the music control and leave a pie open after an
    /// action: menu() is then HostMenu's, where there is one.
    void setShowsMusic(bool shows)
    {
        m_showsMusic = shows;
    }
    /// The home menu (menu format version 2), or "" when it cannot be read.
    Q_INVOKABLE QString menu();
    /// Asks tick-tock-home to run the leaf at `path` ("/"-separated ids, as
    /// the menu has them). Logs a refusal.
    Q_INVOKABLE void activate(const QString &path);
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
    /// A leaf of HostMenu's menu has run: `error` is empty, or why it did not
    /// work, in words for the hub.
    void ran(const QString &path, const QString &error);
    /// tick-tock-home's MenuItemChanged.
    void itemChanged(const QString &path, const QString &item);

private:
    void setAvailable(bool on);
    void setMenuAvailable(bool on);

    QDBusConnection m_bus;
    bool m_available = false;
    int m_askedAgain = 0; ///< Times check() was repeated for a home that did not answer.
    bool m_menuAvailable = false;
    bool m_hostMenuAvailable = false;
    bool m_showsMusic = false;
    bool m_hostMenu = false; ///< The menu last read was HostMenu's.
    bool m_keyed = false; ///< SummonAnchoredKeyed(iisss) is offered.
    QPointF m_origin;
    QString m_screen;
};
