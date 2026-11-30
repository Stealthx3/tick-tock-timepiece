// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The microphone in use, for its status glyph (rule 4.12; maintainer decision
// 32, 2026-11-30): it shows while any app captures audio. Read from PipeWire
// through WirePlumber (libwireplumber-0.5, as tick-tock-controls' volume
// binding does): an app captures while one of its capture streams (a node of
// media.class "Stream/Input/Audio") is running. Left out:
//   - paused (corked) streams, which hold the device open but record nothing;
//   - level meters (stream.monitor = true: PulseAudio's peak-detect streams,
//     such as a volume applet's VU meter), which read levels, not audio.
// GUESS (open point 32 follow-up): capturing a speaker's monitor (a screen
// recorder taking desktop sound) counts too; "any app captures audio".
//
// Unavailable while PipeWire is missing; it reconnects when PipeWire returns.

#pragma once

#include <QBasicTimer>
#include <QObject>
#include <QStringList>

#include <memory>

class MicrophoneStatus : public QObject
{
    Q_OBJECT
    /// Connected to PipeWire.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// Some app captures audio now.
    Q_PROPERTY(bool inUse READ inUse NOTIFY changed)
    /// The apps capturing, by name (application.name, else the stream's
    /// node.name), each once, sorted.
    Q_PROPERTY(QStringList apps READ apps NOTIFY changed)

public:
    explicit MicrophoneStatus(QObject *parent = nullptr);
    ~MicrophoneStatus() override;

    bool available() const
    {
        return m_available;
    }
    bool inUse() const
    {
        return !m_apps.isEmpty();
    }
    QStringList apps() const
    {
        return m_apps;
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
    QStringList m_apps;
};
