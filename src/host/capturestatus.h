// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The camera in use and the screen shared, for their status glyphs (missing
// tools 9 and 10, the maintainer approved 2026-12-22): amber while any app
// records from a camera or captures the screen, as the microphone's (rule
// 4.12, decision 32). Read from PipeWire through WirePlumber, as the
// microphone is: an app's video capture stream (media.class
// "Stream/Input/Video") that is running, followed along its link to the
// video source it reads. A source on a camera device (device.api v4l2 or
// libcamera) is a camera; any other video source (KWin's screen cast, a
// portal's, a virtual one) counts as the screen.
//
// Unavailable while PipeWire is missing; it reconnects when PipeWire returns.

#pragma once

#include <QBasicTimer>
#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QStringList>

#include <memory>

namespace Capture
{
/// What a video source is: "camera" or "screen".
QString sourceKind(const QMap<QString, QString> &sourceProperties);

/// A capture stream as read from PipeWire.
struct Stream {
    quint32 id = 0;
    QString app;
    bool running = false;
};

/// Who records from a camera and who captures the screen, each app once,
/// sorted: from the streams, the links (output node to input node) and the
/// sources' properties by node id.
struct Users {
    QStringList camera;
    QStringList screen;
};
Users users(const QList<Stream> &streams, const QList<QPair<quint32, quint32>> &links, const QHash<quint32, QMap<QString, QString>> &sources);
}

class CaptureStatus : public QObject
{
    Q_OBJECT
    /// Connected to PipeWire.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The apps recording from a camera, by name.
    Q_PROPERTY(QStringList cameraApps READ cameraApps NOTIFY changed)
    /// The apps capturing the screen, by name.
    Q_PROPERTY(QStringList screenApps READ screenApps NOTIFY changed)

public:
    explicit CaptureStatus(QObject *parent = nullptr);
    ~CaptureStatus() override;

    bool available() const
    {
        return m_available;
    }
    QStringList cameraApps() const
    {
        return m_users.camera;
    }
    QStringList screenApps() const
    {
        return m_users.screen;
    }

    struct Private;

Q_SIGNALS:
    void changed();

protected:
    void timerEvent(QTimerEvent *event) override;

private:
    friend struct Private;
    void refresh();
    void connectToPipeWire();
    void disconnectFromPipeWire();

    std::unique_ptr<Private> d;
    QBasicTimer m_retry;
    bool m_available = false;
    Capture::Users m_users;
};
