// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Night light switch (statusbindings.h) against a stand-in
// org.kde.KWin.NightLight on a private session bus (run under
// dbus-run-session). The stand-in has its own connection; it is served by this
// thread's event loop, which is fine because the switch only calls
// asynchronously.

#include "statusbindings.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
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
} // namespace

class StatusBindingsTest : public QObject
{
    Q_OBJECT
private:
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
};

QTEST_GUILESS_MAIN(StatusBindingsTest)
#include "statusbindings_test.moc"
