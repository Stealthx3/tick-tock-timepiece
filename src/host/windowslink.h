// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The overview button (rule 4.7; case study p. 54) through tick-tock-windows:
// org.ticktock.Windows at /Windows (tick-tock-windows#3, its docs/dbus-api.md).
//  - ShowOverview(s source) opens the window overview; The Timepiece passes
//    "timepiece" (rule 5.15: every way in opens the same overview).
//  - OverviewOpen (b) is true while the overview is open: the button is lit.
//    It is read once when the service appears, then followed through
//    org.freedesktop.DBus.Properties.PropertiesChanged (tick-tock-windows#4).
// Both are found by introspection with their exact types, again whenever the
// service's owner changes. Without them the button stays dimmed.

#pragma once

#include <QDBusConnection>
#include <QObject>

class WindowsLink : public QObject
{
    Q_OBJECT
    /// tick-tock-windows offers ShowOverview(s) and OverviewOpen.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The overview is open.
    Q_PROPERTY(bool overviewOpen READ overviewOpen NOTIFY changed)

public:
    explicit WindowsLink(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

    bool available() const
    {
        return m_available;
    }
    bool overviewOpen() const
    {
        return m_open;
    }
    /// Asks tick-tock-windows for the overview. False when it cannot be asked.
    Q_INVOKABLE bool showOverview(const QString &source);

public Q_SLOTS:
    void check();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void read();
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void setState(bool available, bool open);

    QDBusConnection m_bus;
    bool m_available = false;
    bool m_open = false;
};
