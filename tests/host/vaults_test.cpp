// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Plasma Vaults (vaults.h) against a stand-in for its kded module on a
// private session bus (dbus-run-session); and the print jobs' states
// (printjobs.h), when built with libcups.

#include "vaults.h"
#ifdef TT_HAVE_PRINTING
#include "printjobs.h"
#include <cups/cups.h>
#endif

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QTest>

using namespace Qt::StringLiterals;

struct VaultInfo {
    QString name;
    QString device;
    QString mountPoint;
    quint16 status = 2;
    QString message;
    QStringList activities;
    bool offline = false;
};
Q_DECLARE_METATYPE(VaultInfo)
QDBusArgument &operator<<(QDBusArgument &arg, const VaultInfo &v)
{
    arg.beginStructure();
    arg << v.name << v.device << v.mountPoint << v.status << v.message << v.activities << v.offline;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, VaultInfo &v)
{
    arg.beginStructure();
    arg >> v.name >> v.device >> v.mountPoint >> v.status >> v.message >> v.activities >> v.offline;
    arg.endStructure();
    return arg;
}

class FakeVaultModule : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.plasmavault")
public:
    QList<VaultInfo> list;
    QStringList calls;

public Q_SLOTS:
    QList<VaultInfo> availableDevices() const
    {
        return list;
    }
    void openVault(const QString &device)
    {
        calls << u"open "_s + device;
    }
    void closeVault(const QString &device)
    {
        calls << u"close "_s + device;
    }
    void closeAllVaults()
    {
        calls << u"closeAll"_s;
    }
    void openVaultInFileManager(const QString &device)
    {
        calls << u"files "_s + device;
    }

Q_SIGNALS:
    void vaultChanged(const VaultInfo &vault);
};

class VaultsTest : public QObject
{
    Q_OBJECT
    FakeVaultModule module;
    QDBusConnection kded{u"unused"_s};

private Q_SLOTS:
    void initTestCase()
    {
        qDBusRegisterMetaType<VaultInfo>();
        qDBusRegisterMetaType<QList<VaultInfo>>();
        kded = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kded-standin"_s);
        QVERIFY(kded.registerObject(u"/modules/plasmavault"_s, &module, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
    }

    void unavailableWithoutTheModule()
    {
        Vaults vaults;
        QTest::qWait(200);
        QVERIFY(!vaults.available());
        QCOMPARE(vaults.openCount(), 0);
    }

    void followsTheModule()
    {
        module.list = {{u"Work"_s, u"/vaults/work"_s, u"/mnt/work"_s, 1, QString(), {}, false},
                       {u"Private"_s, u"/vaults/private"_s, u"/mnt/private"_s, 2, QString(), {}, false},
                       {u"Old"_s, u"/vaults/old"_s, QString(), 255, u"Cannot mount"_s, {}, false}};
        QVERIFY(kded.registerService(u"org.kde.kded6"_s));
        Vaults vaults;
        QTRY_VERIFY(vaults.available());
        QCOMPARE(vaults.vaults().size(), 3);
        QCOMPARE(vaults.openCount(), 1);
        QCOMPARE(vaults.vaults().at(0).toMap().value(u"name"_s).toString(), u"Work"_s);
        QVERIFY(vaults.vaults().at(0).toMap().value(u"open"_s).toBool());
        QCOMPARE(vaults.vaults().at(2).toMap().value(u"error"_s).toString(), u"Cannot mount"_s);
        vaults.open(u"/vaults/private"_s);
        vaults.lock(u"/vaults/work"_s);
        vaults.showInFileManager(u"/vaults/work"_s);
        vaults.lockAll();
        QTRY_COMPARE(module.calls, (QStringList{u"open /vaults/private"_s, u"close /vaults/work"_s, u"files /vaults/work"_s, u"closeAll"_s}));
        // Opened elsewhere: read again.
        module.list[1].status = 1;
        Q_EMIT module.vaultChanged(module.list[1]);
        QTRY_COMPARE(vaults.openCount(), 2);
        QVERIFY(kded.unregisterService(u"org.kde.kded6"_s));
    }

#ifdef TT_HAVE_PRINTING
    void printJobStates()
    {
        QCOMPARE(Printing::stateText(IPP_JSTATE_PENDING), u"Waiting"_s);
        QCOMPARE(Printing::stateText(IPP_JSTATE_HELD), u"Held"_s);
        QCOMPARE(Printing::stateText(IPP_JSTATE_PROCESSING), u"Printing"_s);
        QCOMPARE(Printing::stateText(IPP_JSTATE_STOPPED), u"Stopped"_s);
        QCOMPARE(Printing::stateText(IPP_JSTATE_COMPLETED), QString()); // no longer active
    }
#endif
};

QTEST_GUILESS_MAIN(VaultsTest)
#include "vaults_test.moc"
