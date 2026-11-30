// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Status sources for the status pie's live values (rule 4.13) and the status
// glyphs (rule 4.12: only what is off, in use or needs attention):
// NetworkManager for Wi-Fi, being offline and a VPN in use, and BlueZ for
// Bluetooth. Both are read over D-Bus (the system bus by default; tests pass
// another connection with stand-in services) and stay unavailable while their
// service is missing.

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QSet>
#include <QStringList>

class NetworkStatus : public QObject
{
    Q_OBJECT
    /// NetworkManager answers.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// Wi-Fi switched on (software and hardware switches).
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY changed)
    /// The active Wi-Fi connection's name, or "".
    Q_PROPERTY(QString wifiName READ wifiName NOTIFY changed)
    /// No connection beyond this machine. GUESS (open point): NetworkManager's
    /// State below "connected (local)".
    Q_PROPERTY(bool offline READ offline NOTIFY changed)
    /// A VPN or WireGuard connection is active.
    Q_PROPERTY(bool vpn READ vpn NOTIFY changed)
    /// Its name, or "".
    Q_PROPERTY(QString vpnName READ vpnName NOTIFY changed)

public:
    explicit NetworkStatus(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::systemBus());

    bool available() const
    {
        return m_available;
    }
    bool wifiEnabled() const
    {
        return m_wifiEnabled;
    }
    QString wifiName() const
    {
        return m_wifiName;
    }
    bool offline() const
    {
        return m_offline;
    }
    bool vpn() const
    {
        return !m_vpnName.isEmpty();
    }
    QString vpnName() const
    {
        return m_vpnName;
    }

public Q_SLOTS:
    void read();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void scheduleRead();

private:
    QDBusConnection m_bus;
    bool m_available = false;
    bool m_wifiEnabled = false;
    QString m_wifiName;
    bool m_offline = false;
    QString m_vpnName;
    bool m_readPending = false;
    QSet<QString> m_watched;
};

class BluetoothStatus : public QObject
{
    Q_OBJECT
    /// BlueZ answers and has an adapter.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// An adapter is powered.
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    /// Names of the connected devices.
    Q_PROPERTY(QStringList connected READ connected NOTIFY changed)

public:
    explicit BluetoothStatus(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::systemBus());

    bool available() const
    {
        return m_available;
    }
    bool powered() const
    {
        return m_powered;
    }
    QStringList connected() const
    {
        return m_connected;
    }

public Q_SLOTS:
    void read();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void scheduleRead();

private:
    QDBusConnection m_bus;
    bool m_available = false;
    bool m_powered = false;
    QStringList m_connected;
    bool m_readPending = false;
    QSet<QString> m_watched;
};
