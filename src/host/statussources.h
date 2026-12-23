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
#include <QTimer>

class NetworkStatus : public QObject
{
    Q_OBJECT
    /// NetworkManager answers.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// Wi-Fi switched on (software and hardware switches).
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY changed)
    /// The active Wi-Fi connection's name, or "".
    Q_PROPERTY(QString wifiName READ wifiName NOTIFY changed)
    /// How strong the active Wi-Fi connection is, 0 to 100, or -1 with none.
    /// Its own signal: it changes every few seconds.
    Q_PROPERTY(int wifiStrength READ wifiStrength NOTIFY wifiStrengthChanged)
    /// No connection beyond this machine. GUESS (open point): NetworkManager's
    /// State below "connected (local)".
    Q_PROPERTY(bool offline READ offline NOTIFY changed)
    /// A VPN or WireGuard connection is active.
    Q_PROPERTY(bool vpn READ vpn NOTIFY changed)
    /// Its name, or "".
    Q_PROPERTY(QString vpnName READ vpnName NOTIFY changed)
    /// A Wi-Fi device exists.
    Q_PROPERTY(bool hasWifi READ hasWifi NOTIFY changed)
    /// A wired (Ethernet) device exists.
    Q_PROPERTY(bool hasWired READ hasWired NOTIFY changed)
    /// A wired connection is active.
    Q_PROPERTY(bool wired READ wired NOTIFY changed)
    /// The Wi-Fi networks in range from the last scan(), strongest first, one
    /// per name: maps of ssid, strength (0 to 100), secured, active, known (a
    /// saved connection exists). Empty while a scan is on its way: an older
    /// list is never shown (maintainer decision 46, 2026-12-01).
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)
    /// A scan() is on its way.
    Q_PROPERTY(bool scanning READ scanning NOTIFY networksChanged)
    /// Mobile broadband switched on (NetworkManager's WwanEnabled).
    Q_PROPERTY(bool wwanEnabled READ wwanEnabled NOTIFY changed)
    /// The hotspot is up: an active connection named as Plasma names its
    /// hotspot (plasma-nm's HotspotName; missing tools 7, approved 2026-12-22).
    Q_PROPERTY(bool hotspot READ hotspot NOTIFY changed)
    /// The hotspot's name and password, as Plasma keeps them (plasma-nm,
    /// [General] HotspotName and HotspotPassword).
    Q_PROPERTY(QString hotspotName READ hotspotName NOTIFY changed)
    Q_PROPERTY(QString hotspotPassword READ hotspotPassword NOTIFY changed)
    /// The saved VPN and WireGuard connections: a list of { path, name,
    /// active }, read by readVpns() (missing tools 8).
    Q_PROPERTY(QVariantList vpnConnections READ vpnConnections NOTIFY changed)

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
    int wifiStrength() const
    {
        return m_wifiStrength;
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
    bool hasWired() const
    {
        return m_hasWired;
    }
    bool wired() const
    {
        return m_wiredActive;
    }
    bool wwanEnabled() const
    {
        return m_wwanEnabled;
    }
    bool hotspot() const
    {
        return !m_hotspotPath.isEmpty();
    }
    QString hotspotName() const;
    QString hotspotPassword() const;
    QVariantList vpnConnections() const
    {
        return m_vpns;
    }

    QVariantList networks() const
    {
        return m_networks;
    }
    bool scanning() const
    {
        return m_scanning;
    }
    /// For tests: how many object paths changes are looked at for.
    int watchedCount() const
    {
        return m_watched.size();
    }

    /// Reads the networks in range again, off the GUI thread (open point 46):
    /// `networks` empties and `scanning` is true until the list is in. Started
    /// by the press on Wi-Fi (decision 31's hold). It also asks
    /// NetworkManager for a new scan, for the next time.
    Q_INVOKABLE void scan();
    /// Switches Wi-Fi on or off (NetworkManager's WirelessEnabled).
    Q_INVOKABLE void setWifiEnabled(bool on);
    /// Connects to the network named `ssid`: its saved connection, or a new
    /// one (NetworkManager asks for the password through the session's
    /// secret agent). Looked up off the GUI thread.
    Q_INVOKABLE void connectTo(const QString &ssid);
    /// Ends the active VPN and WireGuard connections.
    Q_INVOKABLE void disconnectVpn();
    /// Switches mobile broadband on or off (NetworkManager's WwanEnabled).
    Q_INVOKABLE void setWwanEnabled(bool on);
    /// Starts or stops the hotspot, as Plasma's network applet does: a
    /// volatile access point connection on the Wi-Fi device, shared IPv4,
    /// WPA2 with Plasma's password (made, as Plasma makes it, when none is
    /// kept yet).
    Q_INVOKABLE void setHotspot(bool on);
    /// Reads the saved VPN connections again, off the GUI thread.
    Q_INVOKABLE void readVpns();
    /// Activates the saved connection at `path` (a VPN).
    Q_INVOKABLE void activate(const QString &path);

public Q_SLOTS:
    void read();

Q_SIGNALS:
    void changed();
    void wifiStrengthChanged();
    void networksChanged();

private Q_SLOTS:
    void scheduleRead();
    /// The service-wide PropertiesChanged match: reads again only for what matters.
    void onPropertiesChanged(const QDBusMessage &message);

private:
    void setWifiStrength(int strength);
    QDBusConnection m_bus;
    QString m_wifiDevice; ///< The first Wi-Fi device's path.
    QString m_accessPoint; ///< The access point it is connected to: its strength is followed.
    int m_wifiStrength = -1;
    bool m_hasWired = false;
    bool m_wiredActive = false;
    bool m_available = false;
    bool m_wifiEnabled = false;
    QString m_wifiName;
    bool m_offline = false;
    QString m_vpnName;
    bool m_wwanEnabled = false;
    QString m_hotspotPath; ///< The hotspot's active connection, or empty.
    QVariantList m_vpns;
    bool m_reading = false; ///< A read is on its way (off the GUI thread).
    bool m_readAgain = false; ///< Something changed while it was.
    QSet<QString> m_watched; ///< The paths whose changes matter now; replaced on each read.
    QTimer m_debounce; ///< Single-shot, 200 ms: change signals gather into one read.
    QVariantList m_networks;
    bool m_scanning = false;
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
    /// For tests: how many object paths changes are looked at for.
    int watchedCount() const
    {
        return m_watched.size();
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
    /// The service-wide PropertiesChanged match: reads again only for what matters.
    void onPropertiesChanged(const QDBusMessage &message);

private:
    void applyObjects(const QDBusMessage &reply);
    QDBusConnection m_bus;
    bool m_available = false;
    bool m_powered = false;
    QStringList m_connected;
    QVariantList m_devices;
    QStringList m_adapters;
    bool m_reading = false; ///< GetManagedObjects is on its way.
    bool m_readAgain = false; ///< Something changed while it was.
    QSet<QString> m_watched; ///< The paths whose changes matter now; replaced on each read.
    QTimer m_debounce; ///< Single-shot, 200 ms: change signals gather into one read.
};
