// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The keyboard layouts (keyboardlayouts.h) against a stand-in for KWin's
// org.kde.keyboard /Layouts on a private session bus (dbus-run-session). The
// stand-in has its own connection, served by this thread's event loop; the
// layouts only call asynchronously.

#include "keyboardlayouts.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QTest>

using namespace Qt::StringLiterals;

struct LayoutNames {
    QString shortName;
    QString displayName;
    QString longName;
};
Q_DECLARE_METATYPE(LayoutNames)
QDBusArgument &operator<<(QDBusArgument &arg, const LayoutNames &l)
{
    arg.beginStructure();
    arg << l.shortName << l.displayName << l.longName;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, LayoutNames &l)
{
    arg.beginStructure();
    arg >> l.shortName >> l.displayName >> l.longName;
    arg.endStructure();
    return arg;
}

class FakeLayouts : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KeyboardLayouts")
public:
    QList<LayoutNames> list;
    uint current = 0;
    QList<uint> set;

public Q_SLOTS:
    QList<LayoutNames> getLayoutsList() const
    {
        return list;
    }
    uint getLayout() const
    {
        return current;
    }
    bool setLayout(uint index)
    {
        set << index;
        current = index;
        Q_EMIT layoutChanged(index);
        return true;
    }
    void switchToNextLayout()
    {
        setLayout((current + 1) % uint(list.size()));
    }

Q_SIGNALS:
    void layoutChanged(uint index);
    void layoutListChanged();
};

class KeyboardLayoutsTest : public QObject
{
    Q_OBJECT
    FakeLayouts fake;
    QDBusConnection kwin{u"unused"_s};

private Q_SLOTS:
    void initTestCase()
    {
        qDBusRegisterMetaType<LayoutNames>();
        qDBusRegisterMetaType<QList<LayoutNames>>();
        kwin = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin-standin"_s);
        QVERIFY(kwin.registerObject(u"/Layouts"_s, &fake, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
    }

    void unavailableWithoutKWin()
    {
        KeyboardLayouts layouts;
        QTest::qWait(200);
        QVERIFY(!layouts.available());
        QCOMPARE(layouts.current(), -1);
    }

    void followsKWin()
    {
        fake.list = {{u"us"_s, QString(), u"English (US)"_s}, {u"de"_s, u"DE"_s, u"German"_s}};
        fake.current = 1;
        QVERIFY(kwin.registerService(u"org.kde.keyboard"_s));
        KeyboardLayouts layouts;
        QTRY_VERIFY(layouts.available());
        QCOMPARE(layouts.layouts().size(), 2);
        QCOMPARE(layouts.layouts().at(0).toMap().value(u"code"_s).toString(), u"us"_s);
        QCOMPARE(layouts.layouts().at(0).toMap().value(u"name"_s).toString(), u"English (US)"_s);
        QCOMPARE(layouts.layouts().at(1).toMap().value(u"code"_s).toString(), u"DE"_s); // its display name, as Plasma shows it
        QCOMPARE(layouts.current(), 1);
        // Chosen here; switched elsewhere (Meta+Alt+K).
        layouts.setLayout(0);
        QTRY_COMPARE(fake.set, QList<uint>{0});
        QTRY_COMPARE(layouts.current(), 0);
        layouts.next();
        QTRY_COMPARE(layouts.current(), 1);
        // A layout added in System Settings.
        fake.list.append({u"fr"_s, QString(), u"French"_s});
        Q_EMIT fake.layoutListChanged();
        QTRY_COMPARE(layouts.layouts().size(), 3);
        QVERIFY(kwin.unregisterService(u"org.kde.keyboard"_s));
        QTRY_VERIFY(!layouts.available());
    }
};

QTEST_GUILESS_MAIN(KeyboardLayoutsTest)
#include "keyboardlayouts_test.moc"
