// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The status pie's live values that tick-tock-controls does not provide
// (rule 4.13): Do not disturb and Night light as bindings for its flip slices,
// and the power profiles that Battery opens.
//
// A binding is read by name (tick-tock-controls' docs/bindings.md): bindingId,
// value, minimum, maximum, step, page, unit, label, available, hasToggle,
// toggled, toggleLabel, the changed() signal, request(double) and
// requestSwitch(bool). These have no switch: on is the value at its maximum (1).

#pragma once

#include <KConfigWatcher>
#include <KSharedConfig>
#include <QDBusConnection>
#include <QVariantList>
#include <QObject>
#include <QStringList>

class PowerStatus;

/// A two-state binding (0 off, 1 on) with the interface ControlHost reads.
class SwitchBinding : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString bindingId READ bindingId CONSTANT)
    Q_PROPERTY(double value READ value NOTIFY changed)
    Q_PROPERTY(double minimum READ minimum CONSTANT)
    Q_PROPERTY(double maximum READ maximum CONSTANT)
    Q_PROPERTY(double step READ maximum CONSTANT)
    Q_PROPERTY(double page READ maximum CONSTANT)
    Q_PROPERTY(QString unit READ unit CONSTANT)
    Q_PROPERTY(QString label READ label CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool hasToggle READ hasToggle CONSTANT)
    Q_PROPERTY(bool toggled READ isOn NOTIFY changed)
    /// For The Timepiece and tests: on or off.
    Q_PROPERTY(bool on READ isOn NOTIFY changed)

public:
    SwitchBinding(const QString &id, const QString &label, QObject *parent = nullptr);

    QString bindingId() const
    {
        return m_id;
    }
    double value() const
    {
        return m_on ? 1 : 0;
    }
    double minimum() const
    {
        return 0;
    }
    double maximum() const
    {
        return 1;
    }
    QString unit() const
    {
        return {};
    }
    QString label() const
    {
        return m_label;
    }
    bool available() const
    {
        return m_available;
    }
    bool hasToggle() const
    {
        return false;
    }
    bool isOn() const
    {
        return m_on;
    }

    Q_INVOKABLE void request(double v);
    Q_INVOKABLE void requestSwitch(bool on);

Q_SIGNALS:
    void changed();

protected:
    /// Asks the source to switch; it calls setState() once the source agrees.
    virtual void switchSource(bool on) = 0;
    void setState(bool available, bool on);

private:
    QString m_id;
    QString m_label;
    bool m_available = false;
    bool m_on = false;
};

/// `do-not-disturb`: tick-tock-notifications' setting, over its D-Bus
/// interface org.ticktock.Notifications at /Notifications: the DoNotDisturb
/// property, its DoNotDisturbChanged(b) signal and SetDoNotDisturb(b). Each
/// component writes only its own group of ticktockrc (decision 18), so this
/// no longer writes notifications' setting itself. Unavailable (dimmed)
/// while tick-tock-notifications is not running. Nothing blocks.
class DoNotDisturbBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit DoNotDisturbBinding(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

protected:
    void switchSource(bool on) override;

private Q_SLOTS:
    void onChanged(bool on);

private:
    void read();
    QDBusConnection m_bus;
    int m_generation = 0; ///< Drops an answer to an older read.
};

/// `night-light-on`: KWin's night light (org.kde.KWin.NightLight), the
/// status pie's Night light flip slice. (`night-light` is tick-tock-controls'
/// NightLight pair binding, the pad a hold opens, rule 4.13.) On is
/// "enabled and not inhibited"; the flip inhibits it and lifts this process's
/// inhibition, as Plasma's Night Light applet does. KWin drops an inhibition
/// when its holder leaves the bus.
/// PLACEHOLDER (open point): with night light off in System Settings, the
/// flip shows off and turning it on does nothing.
class NightLightSwitch : public SwitchBinding
{
    Q_OBJECT
public:
    explicit NightLightSwitch(QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);
    void read();

private:
    void uninhibit(uint cookie);

    bool m_enabled = false;
    bool m_inhibited = false;
    bool m_nlAvailable = true; ///< Last known "available", kept across unrelated property changes
    uint m_cookie = 0;
    bool m_holding = false; ///< We hold an inhibition (m_cookie)
    bool m_inhibitPending = false; ///< An inhibit call awaits its reply
    bool m_cancelPending = false; ///< Switched back on meanwhile: lift the cookie on arrival
};

class NetworkStatus;
class BluetoothStatus;

/// `output-mute` and `input-mute`: the default output or input muted
/// (AudioDevices), for the indicator pies' Mute flips.
class MuteBinding : public SwitchBinding
{
    Q_OBJECT
public:
    MuteBinding(const QString &id, QObject *audio, bool input, QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private Q_SLOTS:
    void follow();

private:
    QObject *m_audio;
    bool m_input;
};

/// `wifi`: Wi-Fi switched on (NetworkManager), for the Wi-Fi flip slice
/// (maintainer decision 31, 2026-11-30). Unavailable without a Wi-Fi device.
class WifiBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit WifiBinding(NetworkStatus *network, QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private:
    NetworkStatus *m_network;
};

/// `keep-awake`: this process holds sleep and screen locking (PowerStatus),
/// the Battery pie's Keep awake flip. Released when it is turned off or
/// the process ends.
class KeepAwakeBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit KeepAwakeBinding(PowerStatus *power, QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private:
    PowerStatus *m_power;
};

/// `airplane-mode`: Plasma's airplane mode (missing tools 6, the maintainer
/// approved 2026-12-22), the Network pie's flip. On, as plasma-nm does it:
/// Wi-Fi, mobile broadband and Bluetooth off, what was on remembered, and
/// plasma-nm's [General] AirplaneModeEnabled written, so Plasma's applet and
/// the Timepiece agree; off: what was on comes back (Wi-Fi comes back when
/// the Timepiece did not turn it off itself). Follows that setting live.
class AirplaneBinding : public SwitchBinding
{
    Q_OBJECT
public:
    AirplaneBinding(NetworkStatus *network, BluetoothStatus *bluetooth, QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private:
    void follow();
    NetworkStatus *m_network;
    BluetoothStatus *m_bluetooth;
    KSharedConfigPtr m_config;
    KConfigWatcher::Ptr m_watcher;
    bool m_remembered = false; ///< This process turned it on and kept what was on.
    bool m_wifiWas = true;
    bool m_wwanWas = false;
    bool m_bluetoothWas = false;
};

/// `hotspot`: Plasma's Wi-Fi hotspot (missing tools 7), the Network pie's
/// flip. Unavailable without a Wi-Fi device.
class HotspotBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit HotspotBinding(NetworkStatus *network, QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private:
    NetworkStatus *m_network;
};

/// The Timepiece pie's Accessibility ring (missing tools 19, the maintainer
/// approved 2026-12-22), each switched the way System Settings'
/// Accessibility page switches it:
/// - `screen-reader`: kded's screen reader module (/modules/screenreader,
///   org.kde.screenreader: enabled, setEnabled), which starts Orca;
/// - `zoom` and `invert-colors`: KWin's zoom and invert effects, loaded or
///   unloaded at once (/Effects) and kept in kwinrc [Plugins];
/// - `sticky-keys`: kaccessrc [Keyboard] StickyKeys, for kaccess.
/// Each follows its setting when it changes elsewhere.
class ScreenReaderBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit ScreenReaderBinding(QObject *parent = nullptr, const QDBusConnection &bus = QDBusConnection::sessionBus());

protected:
    void switchSource(bool on) override;

private:
    void read();
    QDBusConnection m_bus;
    KConfigWatcher::Ptr m_watcher;
};

class EffectBinding : public SwitchBinding
{
    Q_OBJECT
public:
    EffectBinding(const QString &id, const QString &label, const QString &effect, QObject *parent = nullptr,
                  const QDBusConnection &bus = QDBusConnection::sessionBus());

protected:
    void switchSource(bool on) override;

private:
    void read();
    QString m_effect;
    QDBusConnection m_bus;
    KConfigWatcher::Ptr m_watcher;
};

class StickyKeysBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit StickyKeysBinding(QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private:
    void read();
    KSharedConfigPtr m_config;
    KConfigWatcher::Ptr m_watcher;
};

/// `bluetooth`: an adapter powered (BlueZ), for the Bluetooth flip slice
/// (maintainer decision 31). Unavailable without an adapter.
class BluetoothBinding : public SwitchBinding
{
    Q_OBJECT
public:
    explicit BluetoothBinding(BluetoothStatus *bluetooth, QObject *parent = nullptr);

protected:
    void switchSource(bool on) override;

private:
    BluetoothStatus *m_bluetooth;
};

/// What Battery opens (rule 4.13: power profiles, never power actions):
/// PowerDevil's power profiles (org.kde.Solid.PowerManagement.Actions.
/// PowerProfile, which drives power-profiles-daemon), and the battery's
/// charge from UPower's display device for the slice's live value.
/// Also (the maintainer approved, 2026-12-22, missing tools 11 and 12):
/// keep awake, as Plasma's battery applet's "Manually block sleep and
/// screen locking" (org.freedesktop.PowerManagement.Inhibit and
/// org.freedesktop.ScreenSaver, held by this process); the apps blocking
/// sleep (PowerDevil's PolicyAgent); the battery's health and the other
/// batteries (UPower: a mouse, a headset, a phone).
class PowerStatus : public QObject
{
    Q_OBJECT
    /// Profile names, as PowerDevil gives them ("power-saver", "balanced",
    /// "performance"); empty when no profiles are offered.
    Q_PROPERTY(QStringList profiles READ profiles NOTIFY changed)
    Q_PROPERTY(QString activeProfile READ activeProfile NOTIFY changed)
    /// The battery's charge in percent, or -1 with no battery.
    Q_PROPERTY(int percentage READ percentage NOTIFY changed)
    Q_PROPERTY(bool charging READ charging NOTIFY changed)
    /// The battery is low: UPower's own warning level (low, critical or
    /// action), so the threshold is the system's (rule 4.12).
    Q_PROPERTY(bool low READ low NOTIFY changed)
    /// This process keeps the machine awake (sleep and screen locking held).
    Q_PROPERTY(bool keepAwake READ keepAwake NOTIFY changed)
    /// The other apps blocking sleep now, by name, each once.
    Q_PROPERTY(QStringList inhibitors READ inhibitors NOTIFY changed)
    /// The laptop battery's health (UPower's Capacity), 0..100, or -1.
    Q_PROPERTY(int health READ health NOTIFY changed)
    /// The other batteries: a list of { name, kind, percentage }; kind is
    /// "mouse", "keyboard", "phone", "tablet", "controller", "pen",
    /// "touchpad", "headset", "speakers", "headphones", "remote", "watch"
    /// or "device".
    Q_PROPERTY(QVariantList batteries READ batteries NOTIFY changed)

public:
    explicit PowerStatus(QObject *parent = nullptr);
    ~PowerStatus() override;

    QStringList profiles() const
    {
        return m_profiles;
    }
    QString activeProfile() const
    {
        return m_active;
    }
    int percentage() const
    {
        return m_percentage;
    }
    bool charging() const
    {
        return m_charging;
    }
    bool low() const
    {
        return m_low;
    }
    bool keepAwake() const
    {
        return m_sleepCookie != 0;
    }
    QStringList inhibitors() const
    {
        return m_inhibitors;
    }
    int health() const
    {
        return m_health;
    }
    QVariantList batteries() const
    {
        return m_batteries;
    }

    Q_INVOKABLE void setProfile(const QString &profile);
    Q_INVOKABLE void setKeepAwake(bool on);
    /// Read the apps blocking sleep and every battery again (when the pie opens).
    Q_INVOKABLE void refresh();

    /// UPower's device Type as a kind (see batteries), or "" for a power
    /// supply or line power, which are not "other batteries".
    static QString batteryKind(uint type);
    /// The application name this process inhibits as (left out of inhibitors).
    static QString inhibitorName();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void readProfiles();
    void onProfile(const QString &profile);
    void onProfileChoices(const QStringList &choices);
    void readBattery();
    void readInhibitions();
    void readBatteries();

private:
    void hold(const QString &service, const QString &path, const QString &interface, uint *cookie);
    void release(const QString &service, const QString &path, const QString &interface, uint *cookie);

    bool m_wantAwake = false; ///< Asked for; the holds follow their replies.
    uint m_sleepCookie = 0;
    uint m_lockCookie = 0;
    QStringList m_inhibitors;
    int m_health = -1;
    QVariantList m_batteries;
    QStringList m_profiles;
    QString m_active;
    int m_percentage = -1;
    bool m_charging = false;
    bool m_low = false;
};

/// `notification-hide-delay`: [Notifications] HideDelay in ticktockrc, for
/// the Timepiece pie's dial (maintainer decision 2026-12-04). Available while
/// tick-tock-notifications' schema (notificationssettings.kcfg) is installed;
/// written with KConfig::Notify and followed live. The dial steps through the
/// settings list's delays. "until-dismissed" cannot be a number: it shows as
/// the longest delay (untilDismissed is true), and only the settings page
/// sets it.
class HideDelayBinding : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString bindingId READ bindingId CONSTANT)
    Q_PROPERTY(double value READ value NOTIFY changed)
    Q_PROPERTY(double minimum READ minimum CONSTANT)
    Q_PROPERTY(double maximum READ maximum CONSTANT)
    Q_PROPERTY(double step READ step CONSTANT)
    Q_PROPERTY(double page READ page CONSTANT)
    Q_PROPERTY(QVariantList detents READ detents CONSTANT)
    Q_PROPERTY(QString unit READ unit CONSTANT)
    Q_PROPERTY(QString label READ label CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool hasToggle READ hasToggle CONSTANT)
    Q_PROPERTY(bool toggled READ hasToggle CONSTANT)
    Q_PROPERTY(bool untilDismissed READ untilDismissed NOTIFY changed)

public:
    explicit HideDelayBinding(QObject *parent = nullptr);

    QString bindingId() const
    {
        return QStringLiteral("notification-hide-delay");
    }
    double value() const
    {
        return m_value;
    }
    double minimum() const
    {
        return 3;
    }
    double maximum() const
    {
        return 60;
    }
    double step() const
    {
        return 1;
    }
    double page() const
    {
        return 10;
    }
    QVariantList detents() const
    {
        return {3.0, 5.0, 8.0, 10.0, 15.0, 30.0, 60.0};
    }
    QString unit() const
    {
        return QStringLiteral("s");
    }
    QString label() const
    {
        return QStringLiteral("Hide delay");
    }
    bool available() const
    {
        return m_available;
    }
    bool hasToggle() const
    {
        return false;
    }
    bool untilDismissed() const
    {
        return m_untilDismissed;
    }
    Q_INVOKABLE void request(double seconds);

    /// Reads the file again; `changed` only if what it holds moved. For the
    /// moment the dial is shown: a write whose notification was lost still
    /// counts (tick-tock-table#117).
    void reread();

Q_SIGNALS:
    void changed();

private:
    void read();
    KSharedConfig::Ptr m_config;
    KConfigWatcher::Ptr m_watcher;
    double m_value = 5;
    bool m_available = false;
    bool m_untilDismissed = false;
};
