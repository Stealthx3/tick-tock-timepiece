// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "removabledevices.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDesktopServices>
#include <QFile>
#include <QLocale>
#include <QLoggingCategory>
#include <QPointer>
#include <QProcess>
#include <QStorageInfo>
#include <QUrl>

#include <Solid/Camera>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>
#include <Solid/PortableMediaPlayer>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcDevices, "org.ticktock.timepiece.devices", QtInfoMsg)

namespace RemovableMedia
{
QString sizeText(qint64 bytes)
{
    if (bytes <= 0) {
        return {};
    }
    // A 32 GB stick reads "32 GB", as printed on it (SI units).
    return QLocale().formattedDataSize(bytes, bytes >= 10'000'000'000LL ? 0 : 1, QLocale::DataSizeSIFormat);
}

int usedPercent(qint64 size, qint64 available)
{
    if (size <= 0 || available < 0 || available > size) {
        return -1;
    }
    return int((size - available) * 100 / size);
}

QString fullness(qint64 size, qint64 available)
{
    const int used = usedPercent(size, available);
    if (used < 0) {
        return {};
    }
    return used >= 100 ? u"Full"_s : u"%1% full"_s.arg(used);
}

QString errorText(int error, const QString &op, const QStringList &apps)
{
    // The wording follows Plasma's Disks & Devices (messageinfo.cpp), with
    // "remove" for unmount as there. PLACEHOLDER until a plate has words.
    const bool mount = op == u"mount";
    const bool eject = op == u"eject";
    switch (error) {
    case Solid::NoError:
        return {};
    case Solid::UnauthorizedOperation:
        return mount ? u"Not allowed to open this device"_s : eject ? u"Not allowed to eject this disc"_s : u"Not allowed to remove this device"_s;
    case Solid::DeviceBusy:
        if (mount) {
            return u"Busy: could not open it"_s;
        }
        if (apps.isEmpty()) {
            return u"In use: files on it are open in an app"_s;
        }
        return u"In use by %1"_s.arg(apps.join(u", "_s));
    case Solid::UserCanceled:
        return {};
    case Solid::MissingDriver:
        return u"Can't read this file system"_s;
    default:
        return mount ? u"Could not open this device"_s : eject ? u"Could not eject this disc"_s : u"Could not remove this device"_s;
    }
}

QString shortErrorText(int error, const QString &op)
{
    // PLACEHOLDER wording (the maintainer, 2026-12-22: short texts that fit
    // the fan's hub; the full message stays in the notice).
    switch (error) {
    case Solid::NoError:
    case Solid::UserCanceled:
        return {};
    case Solid::UnauthorizedOperation:
        return u"Not allowed"_s;
    case Solid::DeviceBusy:
        return op == u"mount" ? u"Busy"_s : u"In use"_s;
    case Solid::MissingDriver:
        return u"Can't read"_s;
    default:
        return op == u"mount" ? u"Couldn't open"_s : op == u"eject" ? u"Couldn't eject"_s : u"Couldn't remove"_s;
    }
}

QString iconFor(const QString &kind)
{
    // Ember has none of these yet (the icon thread's list in the design
    // note); Breeze fills in.
    if (kind == u"sd") {
        return u"media-flash-sd-mmc"_s;
    }
    if (kind == u"optical") {
        return u"media-optical"_s;
    }
    if (kind == u"phone") {
        return u"tt-phone"_s;
    }
    if (kind == u"camera") {
        return u"tt-camera"_s;
    }
    if (kind == u"drive") {
        return u"drive-harddisk"_s;
    }
    return u"drive-removable-media-usb-pendrive"_s;
}

QString kindFor(const QString &bus, const QString &driveType, bool optical, bool phone, bool camera, qint64 size)
{
    if (phone) {
        return u"phone"_s;
    }
    if (camera) {
        return u"camera"_s;
    }
    if (optical || driveType == u"CdromDrive") {
        return u"optical"_s;
    }
    if (driveType == u"SdMmc" || driveType == u"CompactFlash" || driveType == u"MemoryStick" || driveType == u"SmartMedia" || driveType == u"Xd") {
        return u"sd"_s;
    }
    // A USB "hard disk" bigger than a stick is a drive. GUESS: 256 GB.
    if (bus == u"usb" && size > 0 && size <= 256'000'000'000LL) {
        return u"usb"_s;
    }
    return bus == u"usb" && size <= 0 ? u"usb"_s : u"drive"_s;
}

bool pulledUnsafely(bool mounted, const QDateTime &lostAt, bool teardownAsked, const QDateTime &now, int graceMs)
{
    if (teardownAsked) {
        return false;
    }
    if (mounted) {
        return true;
    }
    return lostAt.isValid() && lostAt.msecsTo(now) <= graceMs;
}
}

namespace
{
QString busName(Solid::StorageDrive::Bus bus)
{
    switch (bus) {
    case Solid::StorageDrive::Usb:
        return u"usb"_s;
    case Solid::StorageDrive::Ieee1394:
        return u"ieee1394"_s;
    case Solid::StorageDrive::Platform:
        return u"platform"_s;
    default:
        return u"other"_s;
    }
}

QString driveTypeName(Solid::StorageDrive::DriveType type)
{
    switch (type) {
    case Solid::StorageDrive::CdromDrive:
        return u"CdromDrive"_s;
    case Solid::StorageDrive::CompactFlash:
        return u"CompactFlash"_s;
    case Solid::StorageDrive::MemoryStick:
        return u"MemoryStick"_s;
    case Solid::StorageDrive::SmartMedia:
        return u"SmartMedia"_s;
    case Solid::StorageDrive::SdMmc:
        return u"SdMmc"_s;
    case Solid::StorageDrive::Xd:
        return u"Xd"_s;
    default:
        return u"HardDisk"_s;
    }
}

/// The nearest ancestor (or the device itself) that is a storage drive.
Solid::Device driveOf(const Solid::Device &device)
{
    for (Solid::Device d = device; d.isValid(); d = d.parent()) {
        if (d.is<Solid::StorageDrive>()) {
            return d;
        }
    }
    return Solid::Device();
}

QString nameOf(const Solid::Device &d)
{
    const QString product = d.product().trimmed();
    const QString vendor = d.vendor().trimmed();
    if (!product.isEmpty()) {
        return vendor.isEmpty() || product.startsWith(vendor) ? product : vendor + u' ' + product;
    }
    return d.description().isEmpty() ? u"Removable device"_s : d.description();
}

/// The apps holding files open under a path, by name, each once (as Plasma
/// does it: lsof's process ids, named from /proc).
QStringList appsFor(const QList<QByteArray> &pids)
{
    QStringList apps;
    for (const QByteArray &pid : pids) {
        QFile comm(u"/proc/%1/comm"_s.arg(QString::fromLatin1(pid.trimmed())));
        if (pid.trimmed().isEmpty() || !comm.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QString name = QString::fromLocal8Bit(comm.readAll()).trimmed();
        if (!name.isEmpty() && !apps.contains(name)) {
            apps << name;
        }
    }
    return apps;
}
}

RemovableDevices::RemovableDevices(QObject *parent)
    : QObject(parent)
{
    auto *notifier = Solid::DeviceNotifier::instance();
    connect(notifier, &Solid::DeviceNotifier::deviceAdded, this, [this](const QString &udi) {
        addUdi(udi, true);
    });
    connect(notifier, &Solid::DeviceNotifier::deviceRemoved, this, &RemovableDevices::removeUdi);
    // Plasma's predicate (storageinfo.cpp): every kind of storage there is.
    const auto types = {Solid::DeviceInterface::PortableMediaPlayer, Solid::DeviceInterface::Camera, Solid::DeviceInterface::OpticalDisc,
                        Solid::DeviceInterface::StorageVolume};
    for (const auto type : types) {
        for (const Solid::Device &d : Solid::Device::listFromType(type)) {
            addUdi(d.udi(), false);
        }
    }
    QDBusConnection::sessionBus().connect(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s, u"org.freedesktop.Notifications"_s,
                                          u"ActionInvoked"_s, this, SLOT(noticeAction(uint, QString)));
}

RemovableDevices::~RemovableDevices() = default;

void RemovableDevices::setNotify(bool on)
{
    if (on != m_notify) {
        m_notify = on;
        Q_EMIT changed();
    }
}

void RemovableDevices::addUdi(const QString &udi, bool announce)
{
    if (m_volumes.contains(udi) || m_devices.contains(udi)) {
        return;
    }
    Solid::Device device(udi);
    if (!device.isValid()) {
        return;
    }
    const bool phone = device.is<Solid::PortableMediaPlayer>();
    const bool camera = device.is<Solid::Camera>();
    if (phone || camera) {
        Device d;
        d.solid = device;
        d.udi = udi;
        d.label = nameOf(device);
        d.kind = RemovableMedia::kindFor({}, {}, false, phone, camera, -1);
        m_devices.insert(udi, d);
        m_order << udi;
        Q_EMIT changed();
        if (announce) {
            sendNotice(u"added"_s, udi, d.label, u"Connected"_s, RemovableMedia::iconFor(d.kind));
        }
        return;
    }
    const auto *volume = device.as<Solid::StorageVolume>();
    if (!volume || volume->isIgnored()) {
        return;
    }
    const bool optical = device.is<Solid::OpticalDisc>();
    const auto usage = volume->usage();
    if (usage != Solid::StorageVolume::FileSystem && usage != Solid::StorageVolume::Encrypted && !optical) {
        return;
    }
    // An unlocked volume's clear text is a volume of its own, whose parent is
    // the encrypted one: show the clear text in its place.
    Solid::Device parentVolume = device.parent();
    const bool cleartext = parentVolume.isValid() && parentVolume.is<Solid::StorageVolume>()
        && parentVolume.as<Solid::StorageVolume>()->usage() == Solid::StorageVolume::Encrypted;
    Solid::Device driveDevice = driveOf(device);
    const auto *drive = driveDevice.isValid() ? driveDevice.as<Solid::StorageDrive>() : nullptr;
    // Plasma's rule: the drive is removable or hot-pluggable; an optical
    // disc always counts.
    if (!optical && (!drive || !(drive->isRemovable() || drive->isHotpluggable()))) {
        return;
    }
    const auto *access = device.as<Solid::StorageAccess>();
    if (!access && !optical) {
        return;
    }
    const QString deviceId = driveDevice.isValid() ? driveDevice.udi() : udi;
    const bool newDevice = !m_devices.contains(deviceId);
    Device &d = m_devices[deviceId];
    if (newDevice) {
        d.solid = driveDevice.isValid() ? driveDevice : device;
        d.udi = deviceId;
        d.label = driveDevice.isValid() ? nameOf(driveDevice) : nameOf(device);
        d.kind = RemovableMedia::kindFor(drive ? busName(drive->bus()) : QString(), drive ? driveTypeName(drive->driveType()) : QString(), optical, false, false,
                                         drive ? drive->size() : -1);
        d.ejectable = optical || (drive && drive->driveType() == Solid::StorageDrive::CdromDrive);
        d.size = drive ? qint64(drive->size()) : -1;
        m_order << deviceId;
    }
    if (cleartext) {
        // The encrypted volume steps aside for its clear text.
        const QString hidden = parentVolume.udi();
        d.volumes.removeAll(hidden);
        m_volumes.remove(hidden);
    }
    Volume v;
    v.solid = device;
    v.udi = udi;
    v.device = deviceId;
    v.label = volume->label().isEmpty() ? (optical ? nameOf(device) : RemovableMedia::sizeText(qint64(volume->size()))) : volume->label();
    v.size = qint64(volume->size());
    v.locked = usage == Solid::StorageVolume::Encrypted;
    if (access) {
        v.mounted = access->isAccessible();
        v.path = access->filePath();
    }
    m_volumes.insert(udi, v);
    d.volumes << udi;
    refreshSpace(m_volumes[udi]);
    watchVolume(udi);
    Q_EMIT changed();
    if (announce && newDevice) {
        sendNotice(u"added"_s, deviceId, d.label, u"Connected"_s, RemovableMedia::iconFor(d.kind));
    }
}

void RemovableDevices::watchVolume(const QString &udi)
{
    auto *access = m_volumes[udi].solid.as<Solid::StorageAccess>();
    if (!access) {
        return;
    }
    connect(access, &Solid::StorageAccess::accessibilityChanged, this, [this, udi](bool accessible) {
        auto it = m_volumes.find(udi);
        if (it == m_volumes.end()) {
            return;
        }
        const bool was = it->mounted;
        it->mounted = accessible;
        if (const auto *a = it->solid.as<Solid::StorageAccess>()) {
            it->path = a->filePath();
        }
        if (was && !accessible && !it->teardownAsked) {
            it->lostAt = QDateTime::currentDateTimeUtc(); // maybe pulled out: see removeUdi
        }
        // A backend that reports no result (Solid's fake one) is done here.
        if (it->pendingOp == u"mount" && accessible) {
            finish(udi, Solid::NoError, {}, u"mount"_s);
            return;
        }
        if (it->pendingOp == u"unmount" && !accessible) {
            finish(udi, Solid::NoError, {}, u"unmount"_s);
            return;
        }
        refreshSpace(*it);
        Q_EMIT changed();
    });
    connect(access, &Solid::StorageAccess::setupRequested, this, [this, udi] {
        if (auto it = m_volumes.find(udi); it != m_volumes.end()) {
            it->busy = u"mounting"_s;
            it->error.clear();
            Q_EMIT changed();
        }
    });
    connect(access, &Solid::StorageAccess::teardownRequested, this, [this, udi] {
        if (auto it = m_volumes.find(udi); it != m_volumes.end()) {
            it->busy = u"unmounting"_s;
            it->teardownAsked = true; // someone (here, Dolphin, Plasma) asked
            it->error.clear();
            Q_EMIT changed();
        }
    });
    connect(access, &Solid::StorageAccess::setupDone, this, [this](Solid::ErrorType error, const QVariant &info, const QString &u) {
        finish(u, error, info, u"mount"_s);
    });
    connect(access, &Solid::StorageAccess::teardownDone, this, [this](Solid::ErrorType error, const QVariant &info, const QString &u) {
        finish(u, error, info, u"unmount"_s);
    });
}

void RemovableDevices::refreshSpace(Volume &v)
{
    if (!v.mounted || v.path.isEmpty()) {
        v.available = -1;
        return;
    }
    const QStorageInfo info(v.path);
    if (info.isValid() && info.isReady() && info.bytesTotal() > 0) {
        v.size = info.bytesTotal();
        v.available = info.bytesAvailable();
    }
}

void RemovableDevices::removeUdi(const QString &udi)
{
    if (auto vit = m_volumes.find(udi); vit != m_volumes.end()) {
        const Volume v = *vit;
        m_volumes.erase(vit);
        auto dit = m_devices.find(v.device);
        if (dit == m_devices.end()) {
            Q_EMIT changed();
            return;
        }
        const bool pulled = RemovableMedia::pulledUnsafely(v.mounted, v.lostAt, v.teardownAsked || dit->removing, QDateTime::currentDateTimeUtc());
        dit->volumes.removeAll(udi);
        const Device d = *dit;
        if (d.volumes.isEmpty()) {
            m_devices.erase(dit);
            m_order.removeAll(v.device);
        }
        Q_EMIT changed();
        if (pulled) {
            qCInfo(lcDevices) << "pulled out while mounted:" << udi;
            sendNotice(u"pulled"_s, v.device, d.label,
                       u"Pulled out without Safely remove. Files still being written to it may be lost; next time choose Safely remove first."_s,
                       u"tt-warning"_s);
        }
        return;
    }
    if (m_devices.contains(udi)) {
        // The drive itself (or a phone, a camera) went: its volumes with it.
        const Device d = m_devices.take(udi);
        m_order.removeAll(udi);
        bool pulled = false;
        for (const QString &vol : d.volumes) {
            const Volume v = m_volumes.take(vol);
            pulled = pulled || RemovableMedia::pulledUnsafely(v.mounted, v.lostAt, v.teardownAsked || d.removing, QDateTime::currentDateTimeUtc());
        }
        Q_EMIT changed();
        if (pulled) {
            sendNotice(u"pulled"_s, udi, d.label,
                       u"Pulled out without Safely remove. Files still being written to it may be lost; next time choose Safely remove first."_s,
                       u"tt-warning"_s);
        }
    }
}

QVariantList RemovableDevices::devices() const
{
    QVariantList out;
    for (const QString &id : m_order) {
        const auto dit = m_devices.constFind(id);
        if (dit == m_devices.cend()) {
            continue;
        }
        QVariantList volumes;
        qint64 size = 0;
        qint64 available = 0;
        bool known = false;
        QString busy;
        QString error = dit->error;
        for (const QString &vol : dit->volumes) {
            const Volume &v = m_volumes[vol];
            volumes << QVariantMap{{u"id"_s, v.udi},
                                   {u"label"_s, v.label},
                                   {u"mounted"_s, v.mounted},
                                   {u"path"_s, v.path},
                                   {u"busy"_s, v.busy},
                                   {u"error"_s, v.error},
                                   {u"usedPercent"_s, v.mounted ? RemovableMedia::usedPercent(v.size, v.available) : -1},
                                   {u"fullness"_s, v.mounted ? RemovableMedia::fullness(v.size, v.available) : QString()},
                                   {u"size"_s, RemovableMedia::sizeText(v.size)},
                                   {u"locked"_s, v.locked},
                                   {u"canMount"_s, !v.mounted && v.solid.is<Solid::StorageAccess>()}};
            if (v.mounted && v.available >= 0 && v.size > 0) {
                size += v.size;
                available += v.available;
                known = true;
            }
            if (busy.isEmpty()) {
                busy = v.busy;
            }
            if (error.isEmpty()) {
                error = v.error;
            }
        }
        out << QVariantMap{{u"id"_s, dit->udi},
                           {u"label"_s, dit->label},
                           {u"kind"_s, dit->kind},
                           {u"icon"_s, RemovableMedia::iconFor(dit->kind)},
                           {u"ejectable"_s, dit->ejectable},
                           {u"safe"_s, dit->safe},
                           {u"size"_s, RemovableMedia::sizeText(dit->size)},
                           {u"busy"_s, dit->removing ? u"unmounting"_s : busy},
                           {u"error"_s, error},
                           {u"usedPercent"_s, known ? RemovableMedia::usedPercent(size, available) : -1},
                           {u"fullness"_s, known ? RemovableMedia::fullness(size, available) : QString()},
                           {u"volumes"_s, volumes}};
    }
    return out;
}

void RemovableDevices::open(const QString &id)
{
    QString udi = id;
    if (auto dit = m_devices.constFind(id); dit != m_devices.cend()) {
        if (dit->volumes.isEmpty()) {
            // A phone or a camera: the file manager's own way in.
            QDesktopServices::openUrl(QUrl(dit->kind == u"camera" ? u"camera:/"_s : u"mtp:/"_s));
            return;
        }
        udi = dit->volumes.first();
    }
    auto it = m_volumes.find(udi);
    if (it == m_volumes.end()) {
        return;
    }
    if (it->mounted) {
        refreshSpace(*it);
        openPath(it->path);
        return;
    }
    // Mount, then open (Plasma's default action, mountandopenaction.cpp).
    if (!it->solid.is<Solid::StorageAccess>()) {
        return;
    }
    auto *c = new QMetaObject::Connection;
    *c = connect(this, &RemovableDevices::changed, this, [this, udi, c] {
        const auto v = m_volumes.constFind(udi);
        if (v == m_volumes.cend() || !v->error.isEmpty() || (v->mounted && v->busy.isEmpty())) {
            if (v != m_volumes.cend() && v->mounted && v->error.isEmpty()) {
                openPath(v->path);
            }
            disconnect(*c);
            delete c;
        }
    });
    mount(udi);
}

void RemovableDevices::openPath(const QString &path)
{
    if (path.isEmpty()) {
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        qCWarning(lcDevices) << "no file manager opened" << path;
    }
}

void RemovableDevices::mount(const QString &volumeId)
{
    auto it = m_volumes.find(volumeId);
    auto *access = it == m_volumes.end() ? nullptr : it->solid.as<Solid::StorageAccess>();
    if (!access || it->mounted) {
        return;
    }
    it->error.clear();
    it->busy = u"mounting"_s;
    it->pendingOp = u"mount"_s;
    if (auto dit = m_devices.find(it->device); dit != m_devices.end()) {
        dit->safe = false;
    }
    it->teardownAsked = false;
    it->lostAt = {};
    Q_EMIT changed();
    if (!access->setup()) {
        finish(volumeId, Solid::OperationFailed, {}, u"mount"_s);
    }
}

void RemovableDevices::unmount(const QString &volumeId)
{
    auto it = m_volumes.find(volumeId);
    if (it == m_volumes.end()) {
        return;
    }
    Solid::Device &device = it->solid;
    auto *access = device.as<Solid::StorageAccess>();
    it->error.clear();
    it->teardownAsked = true;
    if (device.is<Solid::OpticalDisc>()) {
        // A disc is ejected, as Plasma's unmount action does it.
        auto dit = m_devices.find(it->device);
        auto *drive = dit != m_devices.end() ? dit->solid.as<Solid::OpticalDrive>() : nullptr;
        if (drive) {
            it->busy = u"unmounting"_s;
            it->pendingOp = u"eject"_s;
            Q_EMIT changed();
            connect(drive, &Solid::OpticalDrive::ejectDone, this, [this, volumeId](Solid::ErrorType error, const QVariant &info) {
                finish(volumeId, error, info, u"eject"_s);
            }, Qt::SingleShotConnection);
            if (!drive->eject()) {
                finish(volumeId, Solid::OperationFailed, {}, u"eject"_s);
            }
            return;
        }
    }
    if (!access || !it->mounted) {
        checkRemovalDone(it->device);
        return;
    }
    it->busy = u"unmounting"_s;
    it->pendingOp = u"unmount"_s;
    Q_EMIT changed();
    if (!access->teardown()) {
        finish(volumeId, Solid::OperationFailed, {}, u"unmount"_s);
    }
}

void RemovableDevices::safelyRemove(const QString &deviceId)
{
    auto dit = m_devices.find(deviceId);
    if (dit == m_devices.end() || dit->volumes.isEmpty()) {
        return;
    }
    qCInfo(lcDevices) << "safely remove" << deviceId;
    dit->removing = true;
    dit->error.clear();
    const QStringList volumes = dit->volumes;
    for (const QString &vol : volumes) {
        unmount(vol);
    }
    checkRemovalDone(deviceId);
}

void RemovableDevices::finish(const QString &udi, int error, const QVariant &info, const QString &op)
{
    auto it = m_volumes.find(udi);
    if (it == m_volumes.end()) {
        return;
    }
    it->busy.clear();
    it->pendingOp.clear();
    if (const auto *access = it->solid.as<Solid::StorageAccess>()) {
        it->mounted = access->isAccessible();
        it->path = access->filePath();
    }
    refreshSpace(*it);
    const QString deviceId = it->device;
    const QString label = m_devices.value(deviceId).label;
    if (error == Solid::NoError || error == Solid::UserCanceled) {
        it->error.clear();
        Q_EMIT changed();
        checkRemovalDone(deviceId);
        return;
    }
    if (op != u"mount") {
        it->teardownAsked = false;
        if (auto dit = m_devices.find(deviceId); dit != m_devices.end()) {
            dit->removing = false;
        }
    }
    it->error = RemovableMedia::shortErrorText(error, op); // the pie's; the notice says it all
    qCInfo(lcDevices) << op << "failed for" << udi << error << info;
    Q_EMIT changed();
    if (error == Solid::DeviceBusy && op != u"mount" && !it->path.isEmpty()) {
        // Name the apps holding it, as Plasma does (lsof's process ids).
        auto *lsof = new QProcess(this);
        const QString path = it->path;
        connect(lsof, &QProcess::finished, this, [this, lsof, op, deviceId, label] {
            const QStringList apps = appsFor(lsof->readAllStandardOutput().split('\n'));
            lsof->deleteLater();
            sendNotice(u"error"_s, deviceId, label, RemovableMedia::errorText(Solid::DeviceBusy, op, apps), u"tt-warning"_s);
        });
        connect(lsof, &QProcess::errorOccurred, this, [this, lsof, op, deviceId, label](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) {
                return;
            }
            lsof->deleteLater();
            sendNotice(u"error"_s, deviceId, label, RemovableMedia::errorText(Solid::DeviceBusy, op), u"tt-warning"_s);
        });
        lsof->start(u"lsof"_s, {u"-t"_s, u"--"_s, path});
        return;
    }
    sendNotice(u"error"_s, deviceId, label, RemovableMedia::errorText(error, op), u"tt-warning"_s);
}

void RemovableDevices::checkRemovalDone(const QString &deviceId)
{
    auto dit = m_devices.find(deviceId);
    if (dit == m_devices.end() || !dit->removing) {
        return;
    }
    for (const QString &vol : std::as_const(dit->volumes)) {
        const Volume &v = m_volumes[vol];
        if (v.mounted || !v.busy.isEmpty() || !v.error.isEmpty()) {
            return;
        }
    }
    dit->removing = false;
    dit->safe = true;
    const QString label = dit->label;
    const bool ejectable = dit->ejectable;
    Q_EMIT changed();
    if (!ejectable) {
        sendNotice(u"removable"_s, deviceId, label, u"Safe to remove"_s, u"tt-check"_s);
    }
}

void RemovableDevices::sendNotice(const QString &kind, const QString &deviceId, const QString &title, const QString &text, const QString &icon)
{
    Q_EMIT noticed(kind, deviceId, title, text);
    if (!m_notify) {
        return;
    }
    // A plug-in and Safe to remove are passing news: transient, so they
    // never wait in recall. Errors and a device pulled out stay.
    const bool passing = kind == u"added" || kind == u"removable";
    QVariantMap hints{{u"desktop-entry"_s, u"org.ticktock.Timepiece"_s},
                      {u"category"_s, kind == u"added" ? u"device.added"_s : kind == u"error" ? u"device.error"_s : u"device.removed"_s},
                      {u"urgency"_s, QVariant::fromValue<uchar>(passing ? 0 : 1)}};
    if (passing) {
        hints.insert(u"transient"_s, true);
    }
    QStringList actions;
    if (kind == u"added") {
        actions << u"default"_s << u"Open"_s << u"open"_s << u"Open"_s;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s,
                                                      u"org.freedesktop.Notifications"_s, u"Notify"_s);
    // One notice per device at a time: a newer one replaces it.
    const uint replaces = m_noticeDevice == deviceId ? m_lastNotice : 0;
    msg << u"Removable devices"_s << replaces << icon << title << text << actions << hints << int(passing ? 5000 : -1);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, deviceId] {
        const QDBusPendingReply<uint> reply = *watcher;
        watcher->deleteLater();
        if (reply.isValid()) {
            m_lastNotice = reply.value();
            m_noticeDevice = deviceId;
        }
    });
}

void RemovableDevices::noticeAction(uint id, const QString &key)
{
    if (id == m_lastNotice && id != 0 && (key == u"open" || key == u"default")) {
        open(m_noticeDevice);
    }
}

void RemovableDevices::refresh()
{
    for (auto it = m_volumes.begin(); it != m_volumes.end(); ++it) {
        refreshSpace(*it);
    }
    Q_EMIT changed();
}
