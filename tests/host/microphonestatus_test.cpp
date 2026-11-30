// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The microphone glyph's source (maintainer decision 32) against a real
// PipeWire: its own PipeWire and WirePlumber in a private runtime folder, a
// null audio source standing in for a microphone, and capture streams of the
// test's own (an app recording) from it. Skips when PipeWire, WirePlumber or
// pw-cli are not installed.

#include "microphonestatus.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
/// An app recording: a capture stream from the test microphone, on a
/// PipeWire thread of its own, that reads and drops what it hears.
class CaptureStream
{
public:
    explicit CaptureStream(const char *appName, bool levelMeter = false)
    {
        m_loop = pw_thread_loop_new("tt-capture", nullptr);
        pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Communication",
                                                 PW_KEY_APP_NAME, appName, PW_KEY_TARGET_OBJECT, "tt-test-mic", nullptr);
        if (levelMeter) {
            pw_properties_set(props, PW_KEY_STREAM_MONITOR, "true");
        }
        pw_thread_loop_lock(m_loop);
        pw_thread_loop_start(m_loop);
        m_stream = pw_stream_new_simple(pw_thread_loop_get_loop(m_loop), appName, props, &events, this);
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        spa_audio_info_raw info = {};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.channels = 1;
        info.rate = 48000;
        const spa_pod *params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
        pw_stream_connect(m_stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                          static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS), params, 1);
        pw_thread_loop_unlock(m_loop);
    }
    ~CaptureStream()
    {
        pw_thread_loop_lock(m_loop);
        pw_stream_destroy(m_stream);
        pw_thread_loop_unlock(m_loop);
        pw_thread_loop_stop(m_loop);
        pw_thread_loop_destroy(m_loop);
    }

private:
    static void onProcess(void *data)
    {
        auto *self = static_cast<CaptureStream *>(data);
        if (pw_buffer *buf = pw_stream_dequeue_buffer(self->m_stream)) {
            pw_stream_queue_buffer(self->m_stream, buf);
        }
    }
    static pw_stream_events makeEvents()
    {
        pw_stream_events e{};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.process = onProcess;
        return e;
    }
    static inline const pw_stream_events events = makeEvents();

    pw_thread_loop *m_loop = nullptr;
    pw_stream *m_stream = nullptr;
};
} // namespace

class MicrophoneStatusTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QProcess m_pipewire;
    QProcess m_wireplumber;

private Q_SLOTS:
    void initTestCase()
    {
        for (const char *tool : {"pipewire", "wireplumber", "pw-cli"}) {
            if (QStandardPaths::findExecutable(QString::fromLatin1(tool)).isEmpty()) {
                QSKIP(qPrintable(u"%1 is not installed"_s.arg(QString::fromLatin1(tool))));
            }
        }
        QVERIFY(m_dir.isValid());
        pw_init(nullptr, nullptr);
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
        // A microphone: a null source that drives itself.
        QProcess cli;
        cli.start(u"pw-cli"_s, {u"create-node"_s, u"adapter"_s,
                                u"{ factory.name=support.null-audio-sink node.name=tt-test-mic node.description=\"Test microphone\" "
                                u"media.class=Audio/Source/Virtual audio.position=[ MONO ] object.linger=true }"_s});
        QVERIFY(cli.waitForFinished(5000));
        QCOMPARE(cli.exitCode(), 0);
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

    void showsWhileAnAppRecords()
    {
        MicrophoneStatus mic;
        QTRY_VERIFY_WITH_TIMEOUT(mic.available(), 5000);
        QVERIFY(!mic.inUse());

        auto recorder = std::make_unique<CaptureStream>("TestRecorder");
        QTRY_VERIFY_WITH_TIMEOUT(mic.inUse(), 10000);
        QCOMPARE(mic.apps(), QStringList{u"TestRecorder"_s});
        recorder.reset();
        QTRY_VERIFY_WITH_TIMEOUT(!mic.inUse(), 5000);
        QVERIFY(mic.available());
    }

    void levelMetersDoNotCount()
    {
        MicrophoneStatus mic;
        QTRY_VERIFY_WITH_TIMEOUT(mic.available(), 5000);
        // A VU meter's peak-detect stream (stream.monitor) reads levels only.
        CaptureStream meter("Meter", true);
        auto recorder = std::make_unique<CaptureStream>("TestRecorder");
        QTRY_VERIFY_WITH_TIMEOUT(mic.inUse(), 10000);
        QTest::qWait(500);
        QCOMPARE(mic.apps(), QStringList{u"TestRecorder"_s});
        recorder.reset();
        QTRY_VERIFY_WITH_TIMEOUT(!mic.inUse(), 5000);
    }

    void unavailableWithoutPipeWire()
    {
        MicrophoneStatus mic;
        QTRY_VERIFY_WITH_TIMEOUT(mic.available(), 5000);
        m_wireplumber.terminate();
        m_wireplumber.waitForFinished(3000);
        m_pipewire.terminate();
        m_pipewire.waitForFinished(3000);
        QTRY_VERIFY_WITH_TIMEOUT(!mic.available(), 5000);
        QVERIFY(!mic.inUse());
    }
};

QTEST_GUILESS_MAIN(MicrophoneStatusTest)
#include "microphonestatus_test.moc"
