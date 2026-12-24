// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Night light switch and the power status's keep awake and inhibitors
// (statusbindings.h) against stand-ins for org.kde.KWin.NightLight and
// PowerDevil's services on a private session bus (run under
// dbus-run-session). The stand-in has its own connection; it is served by this
// thread's event loop, which is fine because the switch only calls
// asynchronously.

#include "statusbindings.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QStandardPaths>
#include <QSet>
#include <QTest>

using namespace Qt::StringLiterals;

namespace
{
const QString service = u"org.kde.KWin.NightLight"_s;
const QString path = u"/org/kde/KWin/NightLight"_s;

/// Answers GetAll, inhibit (the reply held back until release()) and uninhibit.
class StandIn : public QDBusVirtualObject
{
    Q_OBJECT
public:
    QVariantMap properties;
    QSet<uint> held; // cookies handed out and not lifted
    int inhibitCalls = 0;
    int uninhibitCalls = 0;
    bool delayInhibit = false;
    bool hasPending = false;

    QString introspect(const QString &) const override
    {
        return {};
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.member() == u"GetAll"_s) {
            connection.send(message.createReply(QVariant::fromValue(properties)));
            return true;
        }
        if (message.member() == u"inhibit"_s) {
            ++inhibitCalls;
            if (delayInhibit) {
                m_pending = message;
                m_pending.setDelayedReply(true);
                hasPending = true;
            } else {
                connection.send(message.createReply(grant()));
            }
            return true;
        }
        if (message.member() == u"uninhibit"_s) {
            ++uninhibitCalls;
            held.remove(message.arguments().value(0).toUInt());
            connection.send(message.createReply());
            return true;
        }
        return false;
    }
    void release(const QDBusConnection &connection)
    {
        hasPending = false;
        connection.send(m_pending.createReply(grant()));
    }

private:
    uint grant()
    {
        held.insert(++m_nextCookie);
        return m_nextCookie;
    }
    QDBusMessage m_pending;
    uint m_nextCookie = 40;
};
/// One inhibition as PowerDevil's PolicyAgent lists it: (app, reason).
struct Inhibition {
    QString app;
    QString reason;
};
QDBusArgument &operator<<(QDBusArgument &arg, const Inhibition &i)
{
    arg.beginStructure();
    arg << i.app << i.reason;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, Inhibition &i)
{
    arg.beginStructure();
    arg >> i.app >> i.reason;
    arg.endStructure();
    return arg;
}

/// Stands in for org.freedesktop.PowerManagement.Inhibit and
/// org.freedesktop.ScreenSaver (Inhibit, UnInhibit) and the PolicyAgent
/// (ListInhibitions), one object per path.
class PowerStandIn : public QDBusVirtualObject
{
    Q_OBJECT
public:
    QSet<uint> held;
    QList<Inhibition> listed;

    QString introspect(const QString &) const override
    {
        return {};
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.member() == u"Inhibit"_s) {
            held.insert(++m_next);
            connection.send(message.createReply(m_next));
            return true;
        }
        if (message.member() == u"UnInhibit"_s) {
            held.remove(message.arguments().value(0).toUInt());
            connection.send(message.createReply());
            return true;
        }
        if (message.member() == u"ListInhibitions"_s) {
            connection.send(message.createReply(QVariant::fromValue(listed)));
            return true;
        }
        return false;
    }

private:
    uint m_next = 7;
};
/// Stands in for kded's screen reader module and KWin's /Effects.
class A11yStandIn : public QDBusVirtualObject
{
    Q_OBJECT
public:
    bool screenReader = false;
    QSet<QString> loaded;
    QString introspect(const QString &) const override
    {
        return {};
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        const QString m = message.member();
        if (m == u"enabled"_s) {
            connection.send(message.createReply(screenReader));
        } else if (m == u"setEnabled"_s) {
            screenReader = message.arguments().value(0).toBool();
            connection.send(message.createReply());
        } else if (m == u"isEffectLoaded"_s) {
            connection.send(message.createReply(loaded.contains(message.arguments().value(0).toString())));
        } else if (m == u"loadEffect"_s) {
            loaded.insert(message.arguments().value(0).toString());
            connection.send(message.createReply(true));
        } else if (m == u"unloadEffect"_s) {
            loaded.remove(message.arguments().value(0).toString());
            connection.send(message.createReply());
        } else {
            return false;
        }
        return true;
    }
};
} // namespace

Q_DECLARE_METATYPE(Inhibition)

class StatusBindingsTest : public QObject
{
    Q_OBJECT
private:
    A11yStandIn m_a11y;
    QDBusConnection m_a11yBus{u"unused-a11y"_s};
    PowerStandIn m_sleep;
    PowerStandIn m_lock;
    PowerStandIn m_agent;
    QDBusConnection m_powerBus{u"unused-power"_s};
    StandIn m_standIn;
    QDBusConnection m_bus{u"unused"_s};

    void propertiesChanged(const QVariantMap &changed)
    {
        QDBusMessage s = QDBusMessage::createSignal(path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
        s << service << changed << QStringList();
        m_bus.send(s);
    }

private Q_SLOTS:
    void initTestCase()
    {
        // The accessibility switches write kwinrc and kaccessrc: Qt's test
        // folder, never the person's.
        QStandardPaths::setTestModeEnabled(true);
        m_a11yBus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"a11y-standin"_s);
        QVERIFY(m_a11yBus.registerVirtualObject(u"/modules/screenreader"_s, &m_a11y, QDBusConnection::SingleNode));
        QVERIFY(m_a11yBus.registerVirtualObject(u"/Effects"_s, &m_a11y, QDBusConnection::SingleNode));
        QVERIFY(m_a11yBus.registerService(u"org.kde.kded6"_s));
        QVERIFY(m_a11yBus.registerService(u"org.kde.KWin"_s));
        // No system bus: the machine's own UPower stays out.
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent");
        qDBusRegisterMetaType<Inhibition>();
        qDBusRegisterMetaType<QList<Inhibition>>();
        m_powerBus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"power-standin"_s);
        QVERIFY(m_powerBus.registerVirtualObject(u"/org/freedesktop/PowerManagement/Inhibit"_s, &m_sleep, QDBusConnection::SingleNode));
        QVERIFY(m_powerBus.registerVirtualObject(u"/ScreenSaver"_s, &m_lock, QDBusConnection::SingleNode));
        QVERIFY(m_powerBus.registerVirtualObject(u"/org/kde/Solid/PowerManagement/PolicyAgent"_s, &m_agent, QDBusConnection::SingleNode));
        for (const QString &name : {u"org.freedesktop.PowerManagement"_s, u"org.freedesktop.ScreenSaver"_s, u"org.kde.Solid.PowerManagement.PolicyAgent"_s}) {
            QVERIFY(m_powerBus.registerService(name));
        }
        m_bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"nightlight-standin"_s);
        QVERIFY(m_bus.registerVirtualObject(path, &m_standIn, QDBusConnection::SingleNode));
        QVERIFY(m_bus.registerService(service));
    }

    void init()
    {
        m_standIn.properties = {{u"available"_s, true}, {u"enabled"_s, true}, {u"inhibited"_s, false}};
        m_standIn.held.clear();
        m_standIn.inhibitCalls = m_standIn.uninhibitCalls = 0;
        m_standIn.delayInhibit = false;
        m_standIn.hasPending = false;
    }

    // TP-06: off then on before the inhibit reply leaves no inhibition behind.
    void quickOffOnLeavesNoInhibition()
    {
        m_standIn.delayInhibit = true;
        NightLightSwitch night;
        QTRY_VERIFY(night.available());
        QVERIFY(night.isOn());

        night.requestSwitch(false);
        QTRY_VERIFY(m_standIn.hasPending);
        night.requestSwitch(true); // before the reply
        m_standIn.release(m_bus);

        QTRY_COMPARE(m_standIn.uninhibitCalls, 1);
        QCOMPARE(m_standIn.inhibitCalls, 1);
        QVERIFY(m_standIn.held.isEmpty());
    }

    // The ordinary round trip still holds and lifts.
    void offThenOnLifts()
    {
        NightLightSwitch night;
        QTRY_VERIFY(night.available());

        night.requestSwitch(false);
        QTRY_COMPARE(m_standIn.held.size(), 1);
        night.requestSwitch(true);
        QTRY_COMPARE(m_standIn.uninhibitCalls, 1);
        QVERIFY(m_standIn.held.isEmpty());
    }

    // TP-07: an unrelated property change does not make it available.
    void unrelatedChangeKeepsUnavailable()
    {
        NightLightSwitch night;
        QTRY_VERIFY(night.available());

        propertiesChanged({{u"available"_s, false}});
        QTRY_VERIFY(!night.available());

        propertiesChanged({{u"currentTemperature"_s, 3000u}, {u"enabled"_s, false}});
        QTRY_VERIFY(!night.isOn()); // the second change has been applied
        QVERIFY(!night.available());
    }

    // Missing tools 12: UPower's device types as the other batteries' kinds;
    // the laptop's own battery and power supplies are not among them.
    void batteryKinds()
    {
        QCOMPARE(PowerStatus::batteryKind(5), u"mouse"_s);
        QCOMPARE(PowerStatus::batteryKind(17), u"headset"_s);
        QCOMPARE(PowerStatus::batteryKind(8), u"phone"_s);
        QCOMPARE(PowerStatus::batteryKind(2), QString());
        QCOMPARE(PowerStatus::batteryKind(1), QString());
        QCOMPARE(PowerStatus::batteryKind(99), u"device"_s);
    }

    // Missing tools 11: Keep awake holds sleep and screen locking, and lets
    // both go; turned off before the answers come, it leaves nothing held.
    void keepAwakeHoldsAndLets()
    {
        PowerStatus power;
        KeepAwakeBinding awake(&power);
        QVERIFY(awake.available());
        QVERIFY(!awake.isOn());
        awake.requestSwitch(true);
        QTRY_VERIFY(awake.isOn());
        QTRY_COMPARE(m_sleep.held.size(), 1);
        QTRY_COMPARE(m_lock.held.size(), 1);
        awake.requestSwitch(false);
        QTRY_VERIFY(m_sleep.held.isEmpty() && m_lock.held.isEmpty());
        QVERIFY(!power.keepAwake());

        power.setKeepAwake(true);
        power.setKeepAwake(false); // before the replies
        QTest::qWait(300);
        QVERIFY(m_sleep.held.isEmpty() && m_lock.held.isEmpty());
        QVERIFY(!power.keepAwake());
    }

    // The apps blocking sleep, each once, without this process's own hold;
    // read again when PowerDevil says they changed.
    void inhibitorsFollowPowerDevil()
    {
        m_agent.listed = {{u"Video Player"_s, u"Playing"_s}, {u"Tick-Tock"_s, u"Keep awake"_s}, {u"Video Player"_s, u"Fullscreen"_s}};
        PowerStatus power;
        QTRY_COMPARE(power.inhibitors(), QStringList{u"Video Player"_s});
        m_agent.listed.append({u"Backup"_s, u"Copying"_s});
        QDBusMessage changed = QDBusMessage::createSignal(u"/org/kde/Solid/PowerManagement/PolicyAgent"_s,
                                                          u"org.kde.Solid.PowerManagement.PolicyAgent"_s, u"InhibitionsChanged"_s);
        changed << QVariant::fromValue(QList<Inhibition>{{u"Backup"_s, u"Copying"_s}}) << QStringList();
        m_powerBus.send(changed);
        QTRY_COMPARE(power.inhibitors(), (QStringList{u"Video Player"_s, u"Backup"_s}));
        m_agent.listed.clear();
    }

    // Missing tools 19 (the maintainer approved, 2026-12-22): the
    // Accessibility ring's switches, as System Settings switches them.
    void accessibilitySwitches()
    {
        ScreenReaderBinding reader;
        QTRY_VERIFY(reader.available());
        QVERIFY(!reader.isOn());
        reader.requestSwitch(true);
        QTRY_VERIFY(m_a11y.screenReader);
        QTRY_VERIFY(reader.isOn());

        EffectBinding zoom(u"zoom"_s, u"Zoom"_s, u"zoom"_s);
        QTRY_VERIFY(zoom.available());
        zoom.requestSwitch(true);
        QTRY_VERIFY(m_a11y.loaded.contains(u"zoom"_s));
        QTRY_VERIFY(zoom.isOn());
        KSharedConfig::openConfig(u"kwinrc"_s)->reparseConfiguration();
        QVERIFY(KConfigGroup(KSharedConfig::openConfig(u"kwinrc"_s), u"Plugins"_s).readEntry("zoomEnabled", false)); // kept
        zoom.requestSwitch(false);
        QTRY_VERIFY(!m_a11y.loaded.contains(u"zoom"_s));
        QTRY_VERIFY(!zoom.isOn());

        StickyKeysBinding sticky;
        QVERIFY(sticky.available());
        QVERIFY(!sticky.isOn());
        sticky.requestSwitch(true);
        QVERIFY(sticky.isOn());
        KSharedConfig::openConfig(u"kaccessrc"_s)->reparseConfiguration();
        QVERIFY(KConfigGroup(KSharedConfig::openConfig(u"kaccessrc"_s), u"Keyboard"_s).readEntry("StickyKeys", false));
    }
};

QTEST_GUILESS_MAIN(StatusBindingsTest)
#include "statusbindings_test.moc"
