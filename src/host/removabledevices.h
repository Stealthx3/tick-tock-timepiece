// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Removable devices for the Timepiece's devices glyph and pie: the
// equivalent of Plasma's Disks & Devices applet (org.kde.plasma.devicenotifier
// in plasma-workspace), on the same backend, Solid (KDE Frameworks), and with
// the same choice of devices:
//   - a storage volume holding a file system (or an encrypted one, locked),
//     on a drive that is removable or hot-pluggable (USB sticks, SD cards,
//     external drives);
//   - an optical disc in its drive;
//   - a phone or media player (MTP) and a camera (PTP), which have no file
//     system to mount and open in the file manager.
// The machine's own disks never show. One device per drive: a drive with
// several partitions is one device with several volumes.
//
// Errors are kept on the volume they belong to until the next action on it
// and are also sent as a notice (Tick-Tock's notifications serve
// org.freedesktop.Notifications). A device pulled out while a volume was
// still mounted, with no Safely remove, gets a notice too.

#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantList>

#include <Solid/Device>

namespace RemovableMedia
{
/// A size as people read it on the box: "32 GB", "980 MB" (SI units).
QString sizeText(qint64 bytes);
/// How full a volume is: "38% full", "Full" at 100%, "" when unknown.
QString fullness(qint64 size, qint64 available);
/// The percentage used (0..100), or -1 when unknown.
int usedPercent(qint64 size, qint64 available);
/// The words for a failed operation. `error` is a Solid::ErrorType value;
/// `op` is "mount", "unmount" or "eject"; `apps` the apps holding files
/// open (for a busy device), maybe empty. Empty for no error.
QString errorText(int error, const QString &op, const QStringList &apps = {});
/// The same failure in Tick-Tock's own few words, short enough for a fan's
/// hub ("Couldn't open", "In use"; the maintainer, 2026-12-22): what the
/// pie shows. The notice keeps errorText(). Empty for no error.
QString shortErrorText(int error, const QString &op);
/// The icon for a device: freedesktop names, which the Ember theme maps
/// where it draws them and Breeze fills in until then.
/// `kind`: "usb", "sd", "drive", "optical", "phone", "camera".
QString iconFor(const QString &kind);
/// What a device is, from Solid's drive facts. `bus`: "usb", "ieee1394",
/// "platform"...; `driveType`: "HardDisk", "SdMmc", "CompactFlash",
/// "MemoryStick", "SmartMedia", "Xd", "CdromDrive", "Floppy", "Tape".
QString kindFor(const QString &bus, const QString &driveType, bool optical, bool phone, bool camera, qint64 size);
/// Was this volume pulled out without Safely remove? It was mounted (now,
/// or until lostAt, at most `graceMs` before `now`), and no one asked to
/// unmount it.
bool pulledUnsafely(bool mounted, const QDateTime &lostAt, bool teardownAsked, const QDateTime &now, int graceMs = 3000);
}

class RemovableDevices : public QObject
{
    Q_OBJECT
    /// Solid is there (always, once built with it).
    Q_PROPERTY(bool available READ available CONSTANT)
    /// The devices, oldest first: a list of
    /// { id, label, kind, icon, ejectable, safe (Safely remove done), busy, error,
    ///   usedPercent, fullness, size,
    ///   volumes: [{ id, label, mounted, path, busy ("mounting", "unmounting" or ""),
    ///               error (shortErrorText's words), usedPercent, fullness, size, locked, canMount }] }
    /// A phone or camera has no volumes; `id` is the Solid UDI of the drive
    /// (or the phone, the camera).
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    /// Send notices through org.freedesktop.Notifications (on by default;
    /// tests turn it off and read noticed()).
    Q_PROPERTY(bool notify READ notify WRITE setNotify NOTIFY changed)

public:
    explicit RemovableDevices(QObject *parent = nullptr);
    ~RemovableDevices() override;

    bool available() const
    {
        return true;
    }
    QVariantList devices() const;
    bool notify() const
    {
        return m_notify;
    }
    void setNotify(bool on);

    /// Open a volume (mounting it first) or a phone or camera in the file
    /// manager. A device's id opens its first volume.
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void mount(const QString &volumeId);
    Q_INVOKABLE void unmount(const QString &volumeId);
    /// Unmount every volume of the device, then eject an optical disc.
    Q_INVOKABLE void safelyRemove(const QString &deviceId);
    /// Read how full each mounted volume is again (when the pie opens).
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();
    /// Every notice, also when `notify` is off. `kind`: "added", "removable"
    /// (safe to pull out), "error", "pulled".
    void noticed(const QString &kind, const QString &deviceId, const QString &title, const QString &text);

private Q_SLOTS:
    void noticeAction(uint id, const QString &key);

private:
    struct Volume {
        // Held for as long as the volume is listed: Solid frees a device's
        // interfaces, and their signals, with its last handle.
        Solid::Device solid;
        QString udi;
        QString device; // its device's id
        QString label;
        QString path;
        bool mounted = false;
        bool locked = false; // an encrypted volume not unlocked
        QString busy;
        QString error;
        qint64 size = -1;
        qint64 available = -1;
        bool teardownAsked = false;
        QDateTime lostAt; // unmounted with no one asking
        QString pendingOp; // the operation whose result is awaited
    };
    struct Device {
        Solid::Device solid; // the drive (or the phone, the camera), held
        QString udi;
        QString label;
        QString kind;
        bool ejectable = false;
        QStringList volumes; // in Solid's order
        bool removing = false; // Safely remove under way
        bool safe = false; // Safely remove done: nothing mounted until the next mount
        qint64 size = -1;
        QString error;
    };

    void addUdi(const QString &udi, bool announce);
    void removeUdi(const QString &udi);
    void watchVolume(const QString &udi);
    void refreshSpace(Volume &v);
    void finish(const QString &udi, int error, const QVariant &info, const QString &op);
    void checkRemovalDone(const QString &deviceId);
    void sendNotice(const QString &kind, const QString &deviceId, const QString &title, const QString &text, const QString &icon);
    void openPath(const QString &path);

    QHash<QString, Volume> m_volumes;
    QHash<QString, Device> m_devices;
    QStringList m_order; // device ids, oldest first
    bool m_notify = true;
    uint m_lastNotice = 0;
    QString m_noticeDevice;
};
