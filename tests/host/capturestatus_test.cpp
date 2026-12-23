// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Who records from a camera and who captures the screen (capturestatus.h),
// from PipeWire's graph as CaptureStatus reads it: the streams, the links and
// the video sources.

#include "capturestatus.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace Capture;

class CaptureStatusTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sourceKinds()
    {
        QCOMPARE(sourceKind({{u"device.api"_s, u"v4l2"_s}}), u"camera"_s);
        QCOMPARE(sourceKind({{u"device.api"_s, u"libcamera"_s}}), u"camera"_s);
        QCOMPARE(sourceKind({{u"media.role"_s, u"Camera"_s}}), u"camera"_s);
        // KWin's screen cast, a portal's, a virtual source: the screen.
        QCOMPARE(sourceKind({{u"node.name"_s, u"kwin-screencast"_s}}), u"screen"_s);
        QCOMPARE(sourceKind({}), u"screen"_s);
    }

    void whoCaptures()
    {
        const QHash<quint32, QMap<QString, QString>> sources{{10, {{u"device.api"_s, u"v4l2"_s}}}, {20, {{u"node.name"_s, u"kwin-screencast"_s}}}};
        const QList<Stream> streams{{100, u"Video Call"_s, true}, {101, u"Recorder"_s, true}, {102, u"Video Call"_s, true},
                                    {103, u"Paused App"_s, false}, {104, u"Unlinked"_s, true}};
        const QList<QPair<quint32, quint32>> links{{10, 100}, {20, 101}, {20, 102}, {10, 103}, {99, 104}};
        const Users u = users(streams, links, sources);
        QCOMPARE(u.camera, QStringList{u"Video Call"_s}); // running only; each app once
        QCOMPARE(u.screen, (QStringList{u"Recorder"_s, u"Video Call"_s})); // sorted
        // Nothing linked to a known source, nothing running: nobody.
        QVERIFY(users(streams, {}, sources).camera.isEmpty());
        QVERIFY(users({}, links, sources).screen.isEmpty());
    }
};

QTEST_GUILESS_MAIN(CaptureStatusTest)
#include "capturestatus_test.moc"
