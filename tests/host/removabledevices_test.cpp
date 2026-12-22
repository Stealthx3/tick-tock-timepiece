// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Removable devices (removabledevices.h): the words, the kinds and the
// pulled-out rule on their own, then the whole class on Solid's fake backend
// (SOLID_FAKEHW, e2e/devices.xml), so no real disk is read or mounted.

#include "removabledevices.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <Solid/SolidNamespace>

using namespace Qt::StringLiterals;
using namespace RemovableMedia;

namespace
{
QVariantMap deviceNamed(const RemovableDevices &d, const QString &label)
{
    for (const QVariant &v : d.devices()) {
        if (v.toMap().value(u"label"_s).toString() == label) {
            return v.toMap();
        }
    }
    return {};
}

QVariantMap volumeOf(const QVariantMap &device, const QString &label)
{
    for (const QVariant &v : device.value(u"volumes"_s).toList()) {
        if (v.toMap().value(u"label"_s).toString() == label) {
            return v.toMap();
        }
    }
    return {};
}

void fakehw(const QString &method, const QString &udi)
{
    // The fake manager lives on this process's own connection.
    auto bus = QDBusConnection::sessionBus();
    // No interface: Qt names it after the app, and finds the method without one.
    QDBusMessage m = QDBusMessage::createMethodCall(bus.baseService(), u"/org/kde/solid/fakehw"_s, QString(), method);
    m << QString(u"/org/kde/solid/fakehw/"_s + udi);
    const QDBusMessage reply = bus.call(m);
    QVERIFY2(reply.type() == QDBusMessage::ReplyMessage, qPrintable(reply.errorMessage()));
}

void setBroken(const QString &udi)
{
    auto bus = QDBusConnection::sessionBus();
    QDBusMessage m = QDBusMessage::createMethodCall(bus.baseService(), u"/org/kde/solid/fakehw/"_s + udi, QString(), u"setBroken"_s);
    m << true;
    const QDBusMessage reply = bus.call(m);
    QVERIFY2(reply.type() == QDBusMessage::ReplyMessage, qPrintable(reply.errorMessage()));
}
}

class RemovableDevicesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sizes()
    {
        QCOMPARE(sizeText(32'000'000'000LL), u"32 GB"_s);
        QCOMPARE(sizeText(0), QString());
        QCOMPARE(usedPercent(100, 62), 38);
        QCOMPARE(fullness(100, 62), u"38% full"_s);
        QCOMPARE(fullness(100, 0), u"Full"_s);
        QCOMPARE(fullness(-1, 0), QString()); // unknown
        QCOMPARE(fullness(100, 200), QString()); // nonsense from a backend
    }

    void errors()
    {
        QCOMPARE(errorText(Solid::NoError, u"unmount"_s), QString());
        QCOMPARE(errorText(Solid::UserCanceled, u"mount"_s), QString()); // a cancelled password prompt says nothing
        QCOMPARE(errorText(Solid::DeviceBusy, u"unmount"_s, {u"dolphin"_s, u"kate"_s}), u"In use by dolphin, kate"_s);
        QCOMPARE(errorText(Solid::DeviceBusy, u"unmount"_s), u"In use: files on it are open in an app"_s);
        QCOMPARE(errorText(Solid::OperationFailed, u"mount"_s), u"Could not open this device"_s);
        QCOMPARE(errorText(Solid::OperationFailed, u"eject"_s), u"Could not eject this disc"_s);
        QCOMPARE(errorText(Solid::UnauthorizedOperation, u"unmount"_s), u"Not allowed to remove this device"_s);
        QCOMPARE(errorText(Solid::MissingDriver, u"mount"_s), u"Can't read this file system"_s);
        // The pie's short words (the maintainer, 2026-12-22).
        QCOMPARE(shortErrorText(Solid::NoError, u"unmount"_s), QString());
        QCOMPARE(shortErrorText(Solid::UserCanceled, u"mount"_s), QString());
        QCOMPARE(shortErrorText(Solid::OperationFailed, u"mount"_s), u"Couldn't open"_s);
        QCOMPARE(shortErrorText(Solid::OperationFailed, u"unmount"_s), u"Couldn't remove"_s);
        QCOMPARE(shortErrorText(Solid::OperationFailed, u"eject"_s), u"Couldn't eject"_s);
        QCOMPARE(shortErrorText(Solid::DeviceBusy, u"unmount"_s), u"In use"_s);
        QCOMPARE(shortErrorText(Solid::DeviceBusy, u"mount"_s), u"Busy"_s);
        QCOMPARE(shortErrorText(Solid::UnauthorizedOperation, u"unmount"_s), u"Not allowed"_s);
        QCOMPARE(shortErrorText(Solid::MissingDriver, u"mount"_s), u"Can't read"_s);
    }

    void kinds()
    {
        QCOMPARE(kindFor(u"usb"_s, u"HardDisk"_s, false, false, false, 32'000'000'000LL), u"usb"_s);
        QCOMPARE(kindFor(u"usb"_s, u"HardDisk"_s, false, false, false, 2'000'000'000'000LL), u"drive"_s);
        QCOMPARE(kindFor(u"usb"_s, u"SdMmc"_s, false, false, false, 64'000'000'000LL), u"sd"_s);
        QCOMPARE(kindFor(u"other"_s, u"CdromDrive"_s, true, false, false, -1), u"optical"_s);
        QCOMPARE(kindFor({}, {}, false, true, false, -1), u"phone"_s);
        QCOMPARE(kindFor({}, {}, false, false, true, -1), u"camera"_s);
        QCOMPARE(iconFor(u"phone"_s), u"tt-phone"_s); // Ember's own
        QCOMPARE(iconFor(u"usb"_s), u"drive-removable-media-usb-pendrive"_s); // Breeze until Ember draws it
    }

    void pulledOut()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        QVERIFY(pulledUnsafely(true, {}, false, now)); // still mounted
        QVERIFY(!pulledUnsafely(true, {}, true, now)); // Safely remove was asked
        QVERIFY(!pulledUnsafely(false, {}, false, now)); // never mounted
        // The system unmounts a pulled device just before it goes.
        QVERIFY(pulledUnsafely(false, now.addMSecs(-500), false, now));
        QVERIFY(!pulledUnsafely(false, now.addSecs(-60), false, now)); // long since unmounted
    }

    void onFakeMachine()
    {
        QTemporaryDir media;
        QVERIFY(media.isValid());
        for (const char *dir : {"TRAVEL", "PHOTOS", "Backups", "Media"}) {
            QVERIFY(QDir(media.path()).mkpath(QString::fromLatin1(dir)));
        }
        QFile in(QStringLiteral(TT_DEVICES_XML));
        QVERIFY(in.open(QIODevice::ReadOnly));
        QFile out(media.filePath(u"machine.xml"_s));
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(in.readAll().replace("@MEDIA@", media.path().toUtf8()));
        out.close();
        qputenv("SOLID_FAKEHW", out.fileName().toUtf8()); // before Solid's first use

        RemovableDevices devices;
        devices.setNotify(false);
        QSignalSpy noticed(&devices, &RemovableDevices::noticed);

        // The internal disk never shows; the rest do, in the order Solid
        // lists them at start (the fake backend: by UDI, phones first).
        QStringList labels;
        for (const QVariant &v : devices.devices()) {
            labels << v.toMap().value(u"label"_s).toString();
        }
        QCOMPARE(labels, (QStringList{u"Acme Phone"_s, u"Acme Portable Drive"_s, u"SD Card"_s, u"Acme USB Stick"_s}));
        QCOMPARE(deviceNamed(devices, u"SD Card"_s).value(u"kind"_s).toString(), u"sd"_s);
        QCOMPARE(deviceNamed(devices, u"Acme Phone"_s).value(u"volumes"_s).toList().size(), 0);

        // The mounted stick knows how full it is (its folder's file system).
        const QVariantMap stick = deviceNamed(devices, u"Acme USB Stick"_s);
        QVERIFY(volumeOf(stick, u"TRAVEL"_s).value(u"mounted"_s).toBool());
        QVERIFY(stick.value(u"fullness"_s).toString().endsWith(u"full"_s) || stick.value(u"fullness"_s).toString() == u"Full"_s);

        // One drive, two partitions: one device.
        const QVariantMap drive = deviceNamed(devices, u"Acme Portable Drive"_s);
        QCOMPARE(drive.value(u"volumes"_s).toList().size(), 2);
        const QString media2 = volumeOf(drive, u"Media"_s).value(u"id"_s).toString();
        devices.mount(media2);
        QTRY_VERIFY(volumeOf(deviceNamed(devices, u"Acme Portable Drive"_s), u"Media"_s).value(u"mounted"_s).toBool());
        QCOMPARE(volumeOf(deviceNamed(devices, u"Acme Portable Drive"_s), u"Media"_s).value(u"busy"_s).toString(), QString());

        // A failed mount: kept on the volume, and a notice.
        setBroken(u"sdcard_1"_s);
        const QString photos = volumeOf(deviceNamed(devices, u"SD Card"_s), u"PHOTOS"_s).value(u"id"_s).toString();
        devices.mount(photos);
        // The pie's short words; the notice keeps the whole message.
        QTRY_COMPARE(volumeOf(deviceNamed(devices, u"SD Card"_s), u"PHOTOS"_s).value(u"error"_s).toString(), u"Couldn't open"_s);
        QCOMPARE(deviceNamed(devices, u"SD Card"_s).value(u"error"_s).toString(), u"Couldn't open"_s);
        QCOMPARE(noticed.last().at(0).toString(), u"error"_s);
        QCOMPARE(noticed.last().at(3).toString(), u"Could not open this device"_s);

        // Safely remove the stick: unmounted, Safe to remove, and no
        // pulled-out notice when it then goes.
        devices.safelyRemove(stick.value(u"id"_s).toString());
        QTRY_VERIFY(!volumeOf(deviceNamed(devices, u"Acme USB Stick"_s), u"TRAVEL"_s).value(u"mounted"_s).toBool());
        QTRY_COMPARE(noticed.last().at(0).toString(), u"removable"_s);
        QVERIFY(deviceNamed(devices, u"Acme USB Stick"_s).value(u"safe"_s).toBool());
        QVERIFY(!deviceNamed(devices, u"SD Card"_s).value(u"safe"_s).toBool()); // never opened is not "safe to remove"
        QCOMPARE(deviceNamed(devices, u"SD Card"_s).value(u"size"_s).toString(), u"64 GB"_s);
        const int before = noticed.size();
        fakehw(u"unplug"_s, u"stick_1"_s);
        fakehw(u"unplug"_s, u"stick"_s);
        QTRY_VERIFY(deviceNamed(devices, u"Acme USB Stick"_s).isEmpty());
        QCOMPARE(noticed.size(), before);

        // The drive pulled out with Media still mounted: one notice.
        fakehw(u"unplug"_s, u"drive_2"_s);
        fakehw(u"unplug"_s, u"drive_1"_s);
        fakehw(u"unplug"_s, u"drive"_s);
        QTRY_VERIFY(deviceNamed(devices, u"Acme Portable Drive"_s).isEmpty());
        QCOMPARE(noticed.size(), before + 1);
        QCOMPARE(noticed.last().at(0).toString(), u"pulled"_s);

        // Plugged back in: an "added" notice, once per device.
        fakehw(u"plug"_s, u"stick"_s);
        fakehw(u"plug"_s, u"stick_1"_s);
        QTRY_VERIFY(!deviceNamed(devices, u"Acme USB Stick"_s).isEmpty());
        QCOMPARE(noticed.last().at(0).toString(), u"added"_s);
        QCOMPARE(noticed.size(), before + 2);
    }
};

QTEST_GUILESS_MAIN(RemovableDevicesTest)
#include "removabledevices_test.moc"
