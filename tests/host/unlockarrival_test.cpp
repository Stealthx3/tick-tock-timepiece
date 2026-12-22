// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The handover from the lock screen: which UnlockFrom calls are read, which
// files are taken for a picture, and when the lock's end plays an arrival,
// against a stand-in org.freedesktop.ScreenSaver on a private session bus.

#include "unlockarrival.h"

#include <QDBusConnection>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
const QString good = uR"({"v":1,"screen":"DP-1","picture":{"x":960,"y":470,"d":130.5,"file":"/a.png"},"left":{"x":24,"y":998,"w":160,"h":48},"right":{"x":1696,"y":998,"w":200,"h":48},"still":false})"_s;
/// Ember's lock screen's own call at 1920x1080, scale 1, as filmed.
const QString ember = uR"({"v":1,"screen":"DP-1","picture":{"x":960,"y":460,"d":160,"file":""},"left":{"x":24,"y":998,"w":160,"h":48},"right":{"x":1736,"y":998,"w":160,"h":48},"still":false})"_s;
QString with(QString s, const QString &from, const QString &to)
{
    Q_ASSERT(s.contains(from));
    return s.replace(from, to);
}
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
    QTemporaryDir m_home;
    static std::optional<LockScreenSpace> screens(const QString &name)
    {
        if (name == u"DP-1"_s) {
            return LockScreenSpace{QSizeF(1920, 1080), 1};
        }
        return std::nullopt;
    }

private Q_SLOTS:
    void initTestCase()
    {
        // The person's picture, as ~/.face.icon.
        qputenv("HOME", QFile::encodeName(m_home.path()));
        QImage face(64, 64, QImage::Format_RGB32);
        face.fill(Qt::cyan);
        QVERIFY(face.save(m_home.filePath(u".face.icon"_s), "PNG"));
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

    // ---- Over the lock screen (docs/status/2026-12-20-unlock-arrival.md).
    void asOnTheLockScreen_data()
    {
        QTest::addColumn<QString>("json");
        QTest::addColumn<QSizeF>("size");
        QTest::addColumn<double>("scale");
        QTest::addColumn<bool>("ok");
        const QSizeF hd(1920, 1080), wide(2752, 1152); // 3440x1440 at 1.25
        QTest::newRow("Ember at 1920x1080") << ember << hd << 1.0 << true;
        QTest::newRow("Ember at 3440x1440, 1.25")
            << uR"({"v":1,"screen":"DP-1","picture":{"x":1376,"y":486.66666666666663,"d":160,"file":""},"left":{"x":24,"y":1070,"w":160,"h":48},"right":{"x":2568,"y":1070,"w":160,"h":48}})"_s
            << wide << 1.25 << true;
        QTest::newRow("Ember at 1280x800")
            << uR"({"v":1,"screen":"DP-1","picture":{"x":640,"y":340.8,"d":118.5,"file":""},"left":{"x":17.8,"y":739.2,"w":118.5,"h":35.6},"right":{"x":1143.7,"y":739.2,"w":118.5,"h":35.6}})"_s
            << QSizeF(1280, 800) << 1.0 << true;
        QTest::newRow("a smaller picture, higher") << with(with(ember, u"\"d\":160"_s, u"\"d\":120"_s), u"\"y\":460"_s, u"\"y\":420"_s) << hd << 1.0 << true;
        QTest::newRow("larger than the login's") << with(ember, u"\"d\":160"_s, u"\"d\":420"_s) << hd << 1.0 << false;
        QTest::newRow("larger at scale 1.25") << with(ember, u"\"d\":160"_s, u"\"d\":170"_s) << hd << 1.25 << false;
        QTest::newRow("not in the middle") << with(ember, u"\"x\":960"_s, u"\"x\":700"_s) << hd << 1.0 << false;
        QTest::newRow("over the field") << with(ember, u"\"y\":460"_s, u"\"y\":700"_s) << hd << 1.0 << false;
        QTest::newRow("over the messages") << with(ember, u"\"y\":460"_s, u"\"y\":800"_s) << hd << 1.0 << false;
        QTest::newRow("a half in the middle") << with(ember, u"\"x\":24,"_s, u"\"x\":880,"_s) << hd << 1.0 << false;
        QTest::newRow("a half up the screen") << with(ember, u"\"y\":998,\"w\":160,\"h\":48},\"right\""_s, u"\"y\":600,\"w\":160,\"h\":48},\"right\""_s) << hd << 1.0 << false;
        QTest::newRow("a half too tall") << with(ember, u"\"y\":998,\"w\":160,\"h\":48},\"right\""_s, u"\"y\":900,\"w\":160,\"h\":146},\"right\""_s) << hd << 1.0 << false;
        QTest::newRow("a half across the middle") << with(ember, u"\"x\":1736,\"y\":998,\"w\":160"_s, u"\"x\":700,\"y\":998,\"w\":1196"_s) << hd << 1.0 << false;
        QTest::newRow("another screen size") << ember << QSizeF(1280, 800) << 1.0 << false;
    }
    void asOnTheLockScreen()
    {
        QFETCH(QString, json);
        QFETCH(QSizeF, size);
        QFETCH(double, scale);
        QFETCH(bool, ok);
        const auto call = UnlockCall::read(json);
        QVERIFY(call);
        QString why;
        QCOMPARE(call->asOnTheLockScreen({size, scale}, &why), ok);
        QCOMPARE(why.isEmpty(), ok);
        if (ok) {
            // All it draws is on the surfaces made as the lock began: the
            // picture with its ring of ticks, and the halves.
            const LockScreenAreas areas = UnlockCall::areas({size, scale});
            const double ring = call->diameter * 0.625;
            QVERIFY(areas.picture.contains(QRectF(call->middle - QPointF(ring, ring), QSizeF(2 * ring, 2 * ring)).intersected(QRectF(QPointF(), size))));
            QVERIFY(areas.left.contains(call->left));
            QVERIFY(areas.right.contains(call->right));
            // And they keep away from the field and from each other.
            QVERIFY(!areas.picture.intersects(areas.left) && !areas.picture.intersects(areas.right) && !areas.left.intersects(areas.right));
        }
    }

    void greeterProcess()
    {
        // KWin's child that runs kscreenlocker_greet: here a copy of sleep by
        // that name, this test's child.
        QTemporaryDir dir;
        const QString sleep = QStandardPaths::findExecutable(u"sleep"_s);
        QVERIFY(!sleep.isEmpty());
        const QString greet = dir.filePath(u"kscreenlocker_greet"_s), other = dir.filePath(u"kscreenlocker_greeter"_s);
        QVERIFY(QFile::copy(sleep, greet) && QFile::copy(sleep, other));
        QProcess greeter, notGreeter;
        greeter.start(greet, {u"30"_s});
        notGreeter.start(other, {u"30"_s});
        QVERIFY(greeter.waitForStarted() && notGreeter.waitForStarted());
        QVERIFY(UnlockArrival::isGreeterProcess(greeter.processId(), ::getpid()));
        QVERIFY(!UnlockArrival::isGreeterProcess(greeter.processId(), ::getppid())); // not KWin's child
        QVERIFY(!UnlockArrival::isGreeterProcess(notGreeter.processId(), ::getpid())); // another program
        QVERIFY(!UnlockArrival::isGreeterProcess(::getpid(), ::getppid()));
        QVERIFY(!UnlockArrival::isGreeterProcess(0, ::getpid()));
        greeter.kill();
        notGreeter.kill();
        greeter.waitForFinished();
        notGreeter.waitForFinished();
    }

    void overlay_data()
    {
        QTest::addColumn<QString>("json");
        QTest::addColumn<QString>("sender");
        QTest::addColumn<bool>("locked");
        QTest::addColumn<QString>("note");
        QTest::newRow("the lock screen's") << ember << u":1.7"_s << true << u"shown"_s;
        QTest::newRow("with the person's picture") << with(ember, u"\"file\":\"\""_s, u"\"file\":\"FACE\""_s) << u":1.7"_s << true << u"shown"_s;
        QTest::newRow("while unlocked") << ember << u":1.7"_s << false << u"refused: the screen is not locked"_s;
        QTest::newRow("from another program") << ember << u":1.8"_s << true << u"refused: not from the lock screen"_s;
        QTest::newRow("not over D-Bus") << ember << QString() << true << u"refused: not from the lock screen"_s;
        QTest::newRow("Ember Still") << with(ember, u"\"still\":false"_s, u"\"still\":true"_s) << u":1.7"_s << true << u"refused: Ember Still"_s;
        QTest::newRow("oversized") << with(ember, u"\"d\":160"_s, u"\"d\":900"_s) << u":1.7"_s << true << u"refused: the picture is larger than the login's"_s;
        QTest::newRow("over the field") << with(ember, u"\"y\":460"_s, u"\"y\":700"_s) << u":1.7"_s << true
                                        << u"refused: the picture is lower than the lock screen has it"_s;
        QTest::newRow("another picture") << with(ember, u"\"file\":\"\""_s, u"\"file\":\"/tmp/a.png\""_s) << u":1.7"_s << true
                                         << u"refused: not the person's picture"_s;
        QTest::newRow("another screen") << with(ember, u"DP-1"_s, u"HDMI-1"_s) << u":1.7"_s << true << u"refused: no such screen"_s;
    }
    void overlay()
    {
        QFETCH(QString, json);
        QFETCH(QString, sender);
        QFETCH(bool, locked);
        QFETCH(QString, note);
        const QString face = QDir::homePath() + u"/.face.icon"_s;
        UnlockArrival arrival;
        arrival.setScreens(screens);
        arrival.setGreeterCheck([](const QString &s) {
            return s == u":1.7"_s;
        });
        QSignalSpy shown(&arrival, &UnlockArrival::overlay), ended(&arrival, &UnlockArrival::overlayEnded);
        m_lock.set(locked);
        QTRY_COMPARE(arrival.locked(), locked);
        if (locked) {
            QTest::qWait(200); // the person's picture is read as the lock begins
        }
        arrival.take(json.replace(u"FACE"_s, face), sender);
        QCOMPARE(arrival.overlayNote(), note);
        QCOMPARE(shown.size(), note == u"shown"_s ? 1 : 0);
        QCOMPARE(arrival.overlaid(), note == u"shown"_s);
        if (!shown.isEmpty()) {
            // The person's picture, read as the lock began, with it at once.
            QCOMPARE(shown.at(0).at(1).value<QImage>().isNull(), !json.contains(face));
        }
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
    }

    void overlayEndsInTime()
    {
        UnlockArrival arrival;
        arrival.setScreens(screens);
        arrival.setGreeterCheck([](const QString &s) {
            return s == u":1.7"_s;
        });
        QSignalSpy shown(&arrival, &UnlockArrival::overlay), ended(&arrival, &UnlockArrival::overlayEnded);
        // Nothing more comes: it ends at the limit, still locked.
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        QElapsedTimer clock;
        clock.start();
        arrival.take(ember, u":1.7"_s);
        QCOMPARE(shown.size(), 1);
        QVERIFY(ended.wait(2000));
        const qint64 ms = clock.elapsed();
        qInfo() << "ended after" << ms << "ms";
        QVERIFY(ms >= UnlockArrival::overlayFor - 5);
        QVERIFY(ms <= UnlockArrival::overlayFor + 50);
        QVERIFY(arrival.overlayNote().startsWith(u"ended: its time is up"_s));
        QVERIFY(!arrival.overlaid());
        // One for each lock: not again until the next.
        arrival.take(ember, u":1.7"_s);
        QCOMPARE(arrival.overlayNote(), u"refused: one for each lock"_s);
        QCOMPARE(shown.size(), 1);
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        // Many in a row: the first is shown; another program's is not even
        // taken while it is; the lock screen's second ends it, and none comes
        // after it in this lock.
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        QSignalSpy coming(&arrival, &UnlockArrival::coming);
        arrival.take(ember, u":1.7"_s);
        QCOMPARE(shown.size(), 2);
        for (int i = 0; i < 20; ++i) {
            arrival.take(with(ember, u"\"d\":160"_s, u"\"d\":900"_s), u":1.8"_s);
        }
        QVERIFY(arrival.overlaid());
        QCOMPARE(coming.size(), 1);
        arrival.take(ember, u":1.7"_s);
        QVERIFY(!arrival.overlaid());
        QCOMPARE(shown.size(), 2);
        QCOMPARE(arrival.overlayNote(), u"refused: one for each lock"_s);
        // A new lock ends it at once.
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        arrival.take(ember, u":1.7"_s);
        QCOMPARE(shown.size(), 3);
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
        QVERIFY(arrival.overlaid()); // until the host has handed over
        ended.clear();
        m_lock.set(true);
        QTRY_COMPARE(ended.size(), 1);
        QVERIFY2(arrival.overlayNote().startsWith(u"ended: locked again"_s), qPrintable(arrival.overlayNote()));
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
    }

    void lookingForTheGreeter()
    {
        // No KWin on this bus: nobody is the lock screen, so nothing is drawn.
        UnlockArrival arrival;
        arrival.setScreens(screens);
        m_lock.set(true);
        QTRY_VERIFY(arrival.locked());
        QTest::qWait(300);
        arrival.take(ember, QDBusConnection::sessionBus().baseService());
        QCOMPARE(arrival.overlayNote(), u"refused: not from the lock screen"_s);
        m_lock.set(false);
        QTRY_VERIFY(!arrival.locked());
    }
};

QTEST_GUILESS_MAIN(UnlockArrivalTest)
#include "unlockarrival_test.moc"
