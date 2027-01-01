// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Volume pie's audio devices (AudioDevices) and its Mute flip
// (MuteBinding "output-mute") against a real PipeWire: its own PipeWire and
// WirePlumber in a private runtime folder, with a two-channel null sink as the
// default output. Above all, that they recover when the default output cannot
// be read for a while (the fault of 2026-12-20); and that an output with
// nothing plugged in is not offered (standincard.h). Skips when PipeWire,
// WirePlumber or their tools are not installed.

#include "audiodevices.h"
#include "standincard.h"
#include "statusbindings.h"

#include <QDeadlineTimer>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <algorithm>
#include <chrono>
#include <memory>
#include <vector>

using namespace Qt::StringLiterals;

namespace ticktock::timepiece::testing
{
extern std::chrono::steady_clock::time_point audioMissedUntil;
extern int audioBlindConnections;
} // namespace ticktock::timepiece::testing

namespace
{
const QString sinkProps = u"{ factory.name=support.null-audio-sink node.name=tt-test-sink node.description=\"Test speakers\" media.class=Audio/Sink "
                          u"audio.position=[ FL FR ] object.linger=true node.always-process=true priority.session=1500 }"_s;

/// pw-cli commands run one after another without blocking the event loop
/// (AudioDevices must see each change as it comes).
class Churn
{
public:
    ~Churn()
    {
        settle(10000);
    }
    void send(const QStringList &args)
    {
        m_queue.append(args);
        startNext();
    }
    /// The output gone, and back after `gapMs` (by a shell: the gap is kept
    /// while this process is busy).
    void replaceSink(int gapMs)
    {
        send({u"sh"_s, u"-c"_s, u"pw-cli destroy tt-test-sink && sleep %1 && pw-cli create-node adapter '%2'"_s.arg(gapMs / 1000.0).arg(sinkProps)});
    }
    /// Waits for every queued command to have run.
    bool settle(int ms)
    {
        QDeadlineTimer deadline(ms);
        while ((m_cli || !m_queue.isEmpty()) && !deadline.hasExpired()) {
            QTest::qWait(10);
        }
        return !m_cli && m_queue.isEmpty();
    }
    int done() const
    {
        return m_done;
    }

private:
    void startNext()
    {
        if (m_cli || m_queue.isEmpty()) {
            return;
        }
        m_cli = std::make_unique<QProcess>();
        m_cli->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        m_cli->setStandardOutputFile(QProcess::nullDevice());
        QObject::connect(m_cli.get(), &QProcess::finished, m_cli.get(), [this](int code) {
            m_done += code == 0;
            m_cli.release()->deleteLater();
            startNext();
        });
        QStringList args = m_queue.takeFirst();
        const QString program = args.first() == "sh"_L1 ? args.takeFirst() : u"pw-cli"_s;
        m_cli->start(program, args);
    }

    QList<QStringList> m_queue;
    std::unique_ptr<QProcess> m_cli;
    int m_done = 0;
};

/// The current output's label, "" with none.
QString current(const AudioDevices &audio)
{
    for (const QVariant &o : audio.outputs()) {
        if (o.toMap().value(u"current"_s).toBool()) {
            return o.toMap().value(u"label"_s).toString();
        }
    }
    return {};
}

/// The outputs offered, by label, joined.
QString offered(const AudioDevices &audio)
{
    QStringList labels;
    for (const QVariant &o : audio.outputs()) {
        labels << o.toMap().value(u"label"_s).toString();
    }
    return labels.join(u'|');
}

/// A card's sink: what its profile device `device` plays through.
QStringList cardSink(const QString &label, StandInCard &card, int device)
{
    return {u"create-node"_s, u"adapter"_s,
            u"{ factory.name=support.null-audio-sink node.name=\"tt-%1\" node.description=\"%1\" media.class=Audio/Sink audio.position=[ FL FR ] "
            u"object.linger=true priority.session=900 device.id=%2 card.profile.device=%3 }"_s.arg(label).arg(card.id()).arg(device)};
}
} // namespace

class AudioDevicesTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QProcess m_pipewire;
    QProcess m_wireplumber;

private Q_SLOTS:
    void initTestCase()
    {
        for (const char *tool : {"pipewire", "wireplumber", "pw-cli", "pw-metadata", "wpctl"}) {
            if (QStandardPaths::findExecutable(QString::fromLatin1(tool)).isEmpty()) {
                QSKIP(qPrintable(u"%1 is not installed"_s.arg(QString::fromLatin1(tool))));
            }
        }
        QVERIFY(m_dir.isValid());
        QFile::setPermissions(m_dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("XDG_RUNTIME_DIR", m_dir.path().toLocal8Bit());
        qunsetenv("PIPEWIRE_RUNTIME_DIR");
        qunsetenv("PIPEWIRE_REMOTE");
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(u"config"_s).toLocal8Bit());
        qputenv("XDG_STATE_HOME", m_dir.filePath(u"state"_s).toLocal8Bit());
        m_pipewire.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        m_pipewire.start(u"pipewire"_s, {});
        QVERIFY(m_pipewire.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(m_dir.filePath(u"pipewire-0"_s)), 5000);
        m_wireplumber.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        m_wireplumber.start(u"wireplumber"_s, {});
        QVERIFY(m_wireplumber.waitForStarted());
        QCOMPARE(QProcess::execute(u"pw-cli"_s, {u"create-node"_s, u"adapter"_s, sinkProps}), 0);
        QTRY_VERIFY_WITH_TIMEOUT(QProcess::execute(u"wpctl"_s, {u"inspect"_s, u"@DEFAULT_AUDIO_SINK@"_s}) == 0, 10000);
    }

    void cleanupTestCase()
    {
        for (QProcess *p : {&m_wireplumber, &m_pipewire}) {
            if (p->state() != QProcess::NotRunning) {
                p->terminate();
                p->waitForFinished(3000);
            }
        }
    }

    void followsTheDefaultOutput()
    {
        AudioDevices audio;
        MuteBinding mute(u"output-mute"_s, &audio, false);
        QTRY_VERIFY_WITH_TIMEOUT(audio.available() && audio.hasOutput(), 10000);
        QCOMPARE(current(audio), u"Test speakers"_s);
        QVERIFY(mute.available());
        audio.setOutputMuted(true);
        QTRY_VERIFY_WITH_TIMEOUT(audio.outputMuted() && mute.isOn(), 5000);
        audio.setOutputMuted(false);
        QTRY_VERIFY_WITH_TIMEOUT(!audio.outputMuted() && !mute.isOn(), 5000);
    }

    void aMissedReadIsReadAgain()
    {
        // The mixer has no volume for the default output yet, and nothing
        // announces when it has: the outputs are listed, Mute is unavailable
        // (as on 2026-12-20), and it reads again until it can, saying so once.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"mixer has no mute for the default output .* trying again"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"default audio devices are readable again"_s));
        ticktock::timepiece::testing::audioMissedUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        AudioDevices audio;
        MuteBinding mute(u"output-mute"_s, &audio, false);
        QTRY_VERIFY_WITH_TIMEOUT(audio.available() && !audio.outputs().isEmpty(), 10000);
        QVERIFY(!audio.hasOutput());
        QVERIFY(!mute.available());
        QTRY_VERIFY_WITH_TIMEOUT(audio.hasOutput(), 10000);
        QVERIFY(std::chrono::steady_clock::now() >= ticktock::timepiece::testing::audioMissedUntil);
        QVERIFY(mute.available());
    }

    void aMixerThatNeverReadsIsReplaced()
    {
        // The mixer never gets the default output (its object manager's
        // activation of the node aborted): after a few tries AudioDevices
        // connects afresh, with a mixer of its own again.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"mixer has no mute for the default output .* trying again"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"still not readable after 6 tries; connecting to PipeWire afresh"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"default audio devices are readable again"_s));
        ticktock::timepiece::testing::audioBlindConnections = 1;
        AudioDevices audio;
        MuteBinding mute(u"output-mute"_s, &audio, false);
        QTRY_VERIFY_WITH_TIMEOUT(audio.hasOutput(), 20000);
        QCOMPARE(ticktock::timepiece::testing::audioBlindConnections, 0);
        QVERIFY(mute.available());
        audio.setOutputMuted(true);
        QTRY_VERIFY_WITH_TIMEOUT(audio.outputMuted(), 5000);
        audio.setOutputMuted(false);
        QTRY_VERIFY_WITH_TIMEOUT(!audio.outputMuted(), 5000);
    }

    void unpluggedOutputsAreNotOffered_data()
    {
        QTest::addColumn<StandInCard::Routes>("routes");
        QTest::newRow("its active route says so") << StandInCard::Routes::Active;
        QTest::newRow("its listed routes say so") << StandInCard::Routes::Listed;
    }
    void unpluggedOutputsAreNotOffered()
    {
        // A card with a speaker and headphones at once: the headphones are
        // offered only while something is plugged in, or the card cannot tell.
        // Picking them else does nothing (WirePlumber passes them over).
        QFETCH(StandInCard::Routes, routes);
        StandInCard card("tt-card", routes);
        StandInCard plain("tt-plain-card", StandInCard::Routes::None); // as a Bluetooth or a Pro Audio one can be
        QTRY_VERIFY_WITH_TIMEOUT(card.id() != SPA_ID_INVALID && plain.id() != SPA_ID_INVALID, 5000);
        Churn churn;
        churn.send(cardSink(u"Speaker"_s, card, 0));
        churn.send(cardSink(u"Headphones"_s, card, 1));
        churn.send(cardSink(u"No routes"_s, plain, 1));
        QVERIFY(churn.settle(10000));
        QCOMPARE(churn.done(), 3);
        const auto remove = qScopeGuard([&churn] {
            for (const char *sink : {"tt-Speaker", "tt-Headphones", "tt-No routes"}) {
                churn.send({u"destroy"_s, QString::fromLatin1(sink)});
            }
        });
        const QString without = u"No routes|Speaker|Test speakers"_s;
        const QString with = u"Headphones|No routes|Speaker|Test speakers"_s;
        AudioDevices audio;
        QTRY_COMPARE_WITH_TIMEOUT(offered(audio), without, 10000);
        // WirePlumber passes them over when picked, so they are not offered.
        audio.setOutput(u"tt-Headphones"_s);
        QTest::qWait(500);
        QCOMPARE(current(audio), u"Test speakers"_s);
        QCOMPARE(offered(audio), without);
        audio.setOutput(u"tt-test-sink"_s);
        // Plugged in and out, while it is open.
        card.setHeadphones(SPA_PARAM_AVAILABILITY_yes);
        QTRY_COMPARE_WITH_TIMEOUT(offered(audio), with, 5000);
        card.setHeadphones(SPA_PARAM_AVAILABILITY_no);
        QTRY_COMPARE_WITH_TIMEOUT(offered(audio), without, 5000);
        card.setHeadphones(SPA_PARAM_AVAILABILITY_unknown);
        QTRY_COMPARE_WITH_TIMEOUT(offered(audio), with, 5000);
        // Picked while plugged in: in use. Unplugged, WirePlumber moves on,
        // and they go.
        audio.setOutput(u"tt-Headphones"_s);
        QTRY_COMPARE_WITH_TIMEOUT(current(audio), u"Headphones"_s, 5000);
        card.setHeadphones(SPA_PARAM_AVAILABILITY_no);
        QTRY_COMPARE_WITH_TIMEOUT(offered(audio), without, 5000);
        QCOMPARE(current(audio), u"Test speakers"_s);
        // Whatever is in use is listed, also when its route says no.
        QCOMPARE(QProcess::execute(u"pw-metadata"_s, {u"-n"_s, u"default"_s, u"0"_s, u"default.audio.sink"_s, u"{\"name\":\"tt-Headphones\"}"_s, u"Spa:String:JSON"_s}), 0);
        QTRY_COMPARE_WITH_TIMEOUT(current(audio), u"Headphones"_s, 5000);
        QCOMPARE(offered(audio), with);
        audio.setOutput(u"tt-test-sink"_s);
        QTRY_COMPARE_WITH_TIMEOUT(current(audio), u"Test speakers"_s, 5000);
        QCOMPARE(offered(audio), without);
    }

    void survivesDeviceChurn_data()
    {
        QTest::addColumn<bool>("another");
        QTest::addColumn<bool>("busy");
        QTest::newRow("alone") << false << false;
        QTest::newRow("beside another output, playing, busy") << true << true;
    }
    void survivesDeviceChurn()
    {
        // A waking monitor or a USB device: the default output destroyed and
        // made again under the same name, quickly and repeatedly, sometimes
        // with no output at all for a moment, also while one starts. Each
        // must end on it, with Mute available.
        QFETCH(bool, another);
        QFETCH(bool, busy);
        constexpr int rounds = 30;
        Churn churn;
        if (another) {
            churn.send({u"create-node"_s, u"adapter"_s,
                        u"{ factory.name=support.null-audio-sink node.name=tt-test-other node.description=\"Other speakers\" media.class=Audio/Sink "
                        u"audio.position=[ FL FR ] object.linger=true node.always-process=true priority.session=500 }"_s});
            churn.send({u"create-node"_s, u"adapter"_s,
                        u"{ factory.name=audiotestsrc node.name=tt-test-player media.class=Stream/Output/Audio node.autoconnect=true "
                        u"object.linger=true audio.position=[ FL FR ] }"_s});
        }
        std::vector<std::unique_ptr<AudioDevices>> devices;
        std::vector<std::unique_ptr<MuteBinding>> mutes;
        const auto add = [&] {
            devices.push_back(std::make_unique<AudioDevices>());
            mutes.push_back(std::make_unique<MuteBinding>(u"output-mute"_s, devices.back().get(), false));
        };
        add();
        QTRY_VERIFY_WITH_TIMEOUT(devices.front()->hasOutput(), 10000);
        quint32 seed = 1;
        const auto next = [&seed](int n) {
            seed = seed * 1103515245 + 12345;
            return int((seed >> 16) % n);
        };
        for (int r = 0; r < rounds; ++r) {
            churn.replaceSink(next(4) == 0 ? 0 : next(60)); // sometimes back at once, else after a gap
            if (r % 8 == 3) {
                add(); // one starting meanwhile
            }
            if (busy) {
                QThread::msleep(next(300)); // as at login: the event loop held up while it all happens
            }
            QVERIFY(churn.settle(10000));
            QTest::qWait(next(80));
        }
        QCOMPARE(churn.done(), rounds + (another ? 2 : 0));
        QTRY_VERIFY_WITH_TIMEOUT(QProcess::execute(u"wpctl"_s, {u"inspect"_s, u"@DEFAULT_AUDIO_SINK@"_s}) == 0, 10000);
        const auto stuck = [&] {
            int n = 0;
            for (std::size_t i = 0; i < devices.size(); ++i) {
                n += !devices[i]->hasOutput() || current(*devices[i]) != "Test speakers"_L1 || !mutes[i]->available();
            }
            return n;
        };
        QTRY_COMPARE_WITH_TIMEOUT(stuck(), 0, 10000);
        qInfo() << "after" << rounds << "rounds, all" << devices.size() << "on the output, Mute available";
        // And it is the live node: a mute reaches it.
        devices.front()->setOutputMuted(true);
        QTRY_VERIFY_WITH_TIMEOUT(devices.back()->outputMuted(), 5000);
        devices.front()->setOutputMuted(false);
        QTRY_VERIFY_WITH_TIMEOUT(!devices.back()->outputMuted(), 5000);
        if (another) {
            churn.send({u"destroy"_s, u"tt-test-player"_s});
            churn.send({u"destroy"_s, u"tt-test-other"_s});
        }
        QVERIFY(churn.settle(10000));
    }
};

QTEST_GUILESS_MAIN(AudioDevicesTest)
#include "audiodevices_test.moc"
