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
#include <QDBusMessage>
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
    /// A Wi-Fi device exists.
    Q_PROPERTY(bool hasWifi READ hasWifi NOTIFY changed)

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
    bool hasWifi() const
    {
        return !m_wifiDevice.isEmpty();
    }

    /// The Wi-Fi networks in range, strongest first, one per name: maps of
    /// ssid, strength (0 to 100), secured, active, known (a saved
    /// connection exists). Read when asked (the hold on Wi-Fi, decision 31);
    /// it also asks for a new scan, for the next time.
    Q_INVOKABLE QVariantList networks();
    /// Switches Wi-Fi on or off (NetworkManager's WirelessEnabled).
    Q_INVOKABLE void setWifiEnabled(bool on);
    /// Connects to the network named `ssid`: its saved connection, or a new
    /// one (NetworkManager asks for the password through the session's
    /// secret agent).
    Q_INVOKABLE void connectTo(const QString &ssid);

public Q_SLOTS:
    void read();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void scheduleRead();

private:
    QString savedConnectionFor(const QByteArray &ssid);
    QString accessPointFor(const QByteArray &ssid);

    QDBusConnection m_bus;
    QString m_wifiDevice; ///< The first Wi-Fi device's path.
    bool m_available = false;
    bool m_wifiEnabled = false;
    QString m_wifiName;
    bool m_offline = false;
    QString m_vpnName;
    bool m_readPending = false;
    bool m_reading = false; ///< A read is on its way (off the GUI thread).
    bool m_readAgain = false; ///< Something changed while it was.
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
    /// The paired devices: maps of path, name, connected; by name.
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)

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
    QVariantList devices() const
    {
        return m_devices;
    }

    /// Switches every adapter on or off (org.bluez.Adapter1 Powered).
    Q_INVOKABLE void setPowered(bool on);
    /// Connects a paired device, or disconnects it when it is connected.
    Q_INVOKABLE void toggleDevice(const QString &path);

public Q_SLOTS:
    void read();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void scheduleRead();

private:
    void applyObjects(const QDBusMessage &reply);
    QDBusConnection m_bus;
    bool m_available = false;
    bool m_powered = false;
    QStringList m_connected;
    QVariantList m_devices;
    QStringList m_adapters;
    bool m_readPending = false;
    bool m_reading = false; ///< GetManagedObjects is on its way.
    bool m_readAgain = false; ///< Something changed while it was.
    QSet<QString> m_watched;
};
