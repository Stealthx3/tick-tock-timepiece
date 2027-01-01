// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The audio devices behind the Volume and Microphone indicator pies: the
// outputs and which is the default, and the mute of the default output and
// input, through WirePlumber. Unavailable while PipeWire is missing; it
// reconnects when PipeWire returns. A default device that WirePlumber names
// but that cannot be read yet is read again until it can (the fault of
// 2026-12-20, docs/status/2026-12-22-volume-after-device-churn.md).

#pragma once

#include <QBasicTimer>
#include <QObject>
#include <QVariantList>

#include <memory>

class AudioDevices : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// The outputs: maps of name, label, current; by label. Not those whose
    /// card says nothing is plugged in (a laptop's headphones), except the
    /// one in use.
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY changed)
    /// There is a default output, and its mute can be read.
    Q_PROPERTY(bool hasOutput READ hasOutput NOTIFY changed)
    Q_PROPERTY(bool outputMuted READ outputMuted NOTIFY changed)
    /// There is a default input.
    Q_PROPERTY(bool hasInput READ hasInput NOTIFY changed)
    Q_PROPERTY(bool inputMuted READ inputMuted NOTIFY changed)

public:
    explicit AudioDevices(QObject *parent = nullptr);
    ~AudioDevices() override;

    bool available() const
    {
        return m_available;
    }
    QVariantList outputs() const
    {
        return m_outputs;
    }
    bool hasOutput() const
    {
        return m_hasOutput;
    }
    bool outputMuted() const
    {
        return m_outputMuted;
    }
    bool hasInput() const
    {
        return m_hasInput;
    }
    bool inputMuted() const
    {
        return m_inputMuted;
    }

    /// Makes the output with this node name the default.
    Q_INVOKABLE void setOutput(const QString &name);
    Q_INVOKABLE void setOutputMuted(bool muted);
    Q_INVOKABLE void setInputMuted(bool muted);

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
    void setMuted(const char *mediaClass, bool muted);
    /// Why a default device cannot be read although WirePlumber names one
    /// ("" when all can): read again, backing off, connecting afresh every
    /// few tries.
    void unreadable(const QString &cause);

    std::unique_ptr<Private> d;
    QBasicTimer m_retry;
    QBasicTimer m_reread;
    int m_rereadAttempt = 0;
    QString m_unreadable;
    QString m_warned; ///< The cause last logged.
    unsigned m_lastSink = 0xffffffff;
    bool m_available = false;
    QVariantList m_outputs;
    bool m_hasOutput = false;
    bool m_outputMuted = false;
    bool m_hasInput = false;
    bool m_inputMuted = false;
};
