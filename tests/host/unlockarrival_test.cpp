// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The handover from the lock screen: which UnlockFrom calls are read, which
// files are taken for a picture, and when the lock's end plays an arrival,
// against a stand-in org.freedesktop.ScreenSaver on a private session bus.

#include "unlockarrival.h"

#include <QDBusConnection>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

using namespace Qt::StringLiterals;

namespace
{
const QString good = uR"({"v":1,"screen":"DP-1","picture":{"x":960,"y":470,"d":130.5,"file":"/a.png"},"left":{"x":24,"y":998,"w":160,"h":48},"right":{"x":1696,"y":998,"w":200,"h":48},"still":false})"_s;
}

/// Plasma's lock as D-Bus shows it.
class ScreenSaver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")

public:
    bool active = false;
    void set(bool on)
    {
        active = on;
        Q_EMIT ActiveChanged(on);
    }
public Q_SLOTS:
    bool GetActive() const
    {
        return active;
    }
Q_SIGNALS:
    void ActiveChanged(bool active);
};

class UnlockArrivalTest : public QObject
{
    Q_OBJECT

private:
    ScreenSaver m_lock;

private Q_SLOTS:
    void initTestCase()
    {
        auto bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(u"/ScreenSaver"_s, &m_lock, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService(u"org.freedesktop.ScreenSaver"_s));
    }

    void reads()
    {
        const auto call = UnlockCall::read(good);
        QVERIFY(call);
        QCOMPARE(call->screen, u"DP-1"_s);
        QCOMPARE(call->middle, QPointF(960, 470));
        QCOMPARE(call->diameter, 130.5);
        QCOMPARE(call->file, u"/a.png"_s);
        QCOMPARE(call->left, QRectF(24, 998, 160, 48));
        QCOMPARE(call->right, QRectF(1696, 998, 200, 48));
        QVERIFY(!call->still);
        QVERIFY(call->fits(QSizeF(1920, 1080)));
        QVERIFY(!call->fits(QSizeF(1280, 800)));
        // What may be left out.
        QVERIFY(UnlockCall::read(QString(good).remove(uR"(,"file":"/a.png")"_s).remove(uR"(,"still":false)"_s)));
    }
    void refuses_data()
    {
        QTest::addColumn<QString>("json");
        const auto with = [](const char *a, const char *b) {
            QString s = good;
            const QString from = QString::fromLatin1(a);
            Q_ASSERT(s.contains(from));
            return s.replace(from, QString::fromLatin1(b));
        };
        QTest::newRow("empty") << QString();
        QTest::newRow("broken") << good.left(60);
        QTest::newRow("not an object") << u"[1]"_s;
        QTest::newRow("another version") << with("\"v\":1", "\"v\":2");
        QTest::newRow("version as text") << with("\"v\":1", "\"v\":\"1\"");
        QTest::newRow("no screen") << with("\"DP-1\"", "\"\"");
        QTest::newRow("a screen that is a number") << with("\"DP-1\"", "7");
        QTest::newRow("x as text") << with("960", "\"960\"");
        QTest::newRow("no x") << with("\"x\":960,", "");
        QTest::newRow("off the screen") << with("960", "-5");
        QTest::newRow("far off the screen") << with("960", "1e300");
        QTest::newRow("too large a number") << with("960", "1e999");
        QTest::newRow("no size") << with("130.5", "0");
        QTest::newRow("a file that is a list") << with("\"/a.png\"", "[]");
        QTest::newRow("no half") << with("\"left\"", "\"let\"");
        QTest::newRow("a half with no width") << with("\"w\":160", "\"w\":-160");
        QTest::newRow("still as text") << with("false", "\"no\"");
        QTest::newRow("too long") << good + QString(9000, u' ');
    }
    void refuses()
    {
        QFETCH(QString, json);
        QString why;
        QVERIFY(!UnlockCall::read(json, &why));
        QVERIFY(!why.isEmpty());
    }

    void takesOrdinaryPicturesOnly()
    {
        QTemporaryDir dir;
        const QString png = dir.filePath(u"me.png"_s);
        QImage image(300, 200, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(png));
        const QImage round = readUnlockPicture(png, 128);
        QCOMPARE(round.size(), QSize(128, 128));
        QCOMPARE(round.pixelColor(64, 64), QColor(Qt::red));
        QCOMPARE(round.pixelColor(64, 2), QColor(Qt::red)); // it fills the circle
        QCOMPARE(round.pixelColor(2, 2).alpha(), 0);
        // By its content, through a link, as ~/.face.icon is.
        const QString link = dir.filePath(u".face.icon"_s);
        QVERIFY(QFile::link(png, link));
        QVERIFY(!readUnlockPicture(link, 128).isNull());

        const auto file = [&dir](const QString &name, const QByteArray &data) {
            QFile f(dir.filePath(name));
            return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() ? f.fileName() : QString();
        };
        QVERIFY(readUnlockPicture(QString(), 128).isNull());
        QVERIFY(readUnlockPicture(u"me.png"_s, 128).isNull()); // a path, not a name
        QVERIFY(readUnlockPicture(dir.filePath(u"none.png"_s), 128).isNull());
        QVERIFY(readUnlockPicture(dir.path(), 128).isNull());
        QVERIFY(readUnlockPicture(u"/dev/zero"_s, 128).isNull());
        QVERIFY(readUnlockPicture(file(u"empty.png"_s, ""), 128).isNull());
        QVERIFY(readUnlockPicture(file(u"text.png"_s, "not a picture"), 128).isNull());
        QVERIFY(readUnlockPicture(file(u"a.svg"_s, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"9\" height=\"9\"/>"), 128).isNull());
        const QString fifo = dir.filePath(u"fifo"_s);
        QCOMPARE(::mkfifo(QFile::encodeName(fifo).constData(), 0600), 0);
        QVERIFY(readUnlockPicture(fifo, 128).isNull()); // and does not wait for it
        // A picture that says it is enormous is not made room for.
        QVERIFY(readUnlockPicture(file(u"huge.bmp"_s, QByteArray::fromHex("424d3600000000000000360000002800000000000100000001000100180000000000"
                                                                         "000000000000000000000000000000000000")), 128).isNull());
    }

    void playsWhenTheLockEnds()
    {
        UnlockArrival arrival;
        QSignalSpy coming(&arrival, &UnlockArrival::coming), arrived(&arrival, &UnlockArrival::arrived), off(&arrival, &UnlockArrival::calledOff),
            picture(&arrival, &UnlockArrival::picture);
        // The lock ends with no call: nothing.
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        QCOMPARE(arrived.size(), 0);
        // With one.
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        off.clear();
        arrival.take(good);
        QCOMPARE(coming.size(), 1);
        QTRY_COMPARE(picture.size(), 1); // there is none, and it says so
        QCOMPARE(arrived.size(), 0);
        m_lock.set(false);
        QTRY_COMPARE(arrived.size(), 1);
        // Once: it is forgotten.
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        QCOMPARE(arrived.size(), 1);
        // One that cannot be read, also after a good one.
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        off.clear();
        arrival.take(good);
        arrival.take(u"{"_s);
        QCOMPARE(off.size(), 1);
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        QCOMPARE(arrived.size(), 1);
        // Locked again before it could play.
        arrival.take(good);
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        QCOMPARE(arrived.size(), 1);
    }
    void anOldCallIsForgotten()
    {
        UnlockArrival arrival;
        QSignalSpy arrived(&arrival, &UnlockArrival::arrived), off(&arrival, &UnlockArrival::calledOff);
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        off.clear();
        arrival.take(good);
        QTRY_COMPARE(off.size(), 1); // after 3 s
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        QCOMPARE(arrived.size(), 0);
    }
    void startedWhileLocked()
    {
        m_lock.active = true;
        UnlockArrival arrival;
        QTRY_VERIFY(arrival.locked());
        m_lock.active = false;
    }
};

QTEST_GUILESS_MAIN(UnlockArrivalTest)
#include "unlockarrival_test.moc"
