// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QAudioDevice>
#include <QAudioSource>
#include <QFile>
#include <QIODevice>
#include <QObject>
#include <QVariantList>

namespace dfdx {

class AudioCaptureBuffer;

class AudioRecorder : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(double audioLevel READ audioLevel NOTIFY audioLevelChanged)
    Q_PROPERTY(QVariantList inputDevices READ inputDevices NOTIFY devicesChanged)

public:
    explicit AudioRecorder(QObject* parent = nullptr);
    ~AudioRecorder() override;

    bool recording() const { return m_recording; }
    double audioLevel() const { return m_audioLevel; }
    QVariantList inputDevices() const;

    Q_INVOKABLE void refreshDevices();
    bool start(const QString& wavOutputPath, const QString& preferredDeviceId = QString());
    QString stop();
    void abort();

    QString lastError() const { return m_lastError; }

signals:
    void recordingChanged();
    void audioLevelChanged();
    void devicesChanged();
    void levelSample(double level);

private:
    friend class AudioCaptureBuffer;
    void handlePcmChunk(const char* data, qint64 len);
    bool writeWavHeader(QFile& f, quint32 dataBytes);

    QAudioSource* m_source = nullptr;
    AudioCaptureBuffer* m_buffer = nullptr;
    QFile m_wavFile;
    QString m_wavPath;
    QString m_lastError;
    quint32 m_pcmBytesWritten = 0;
    bool m_recording = false;
    double m_audioLevel = 0.0;
};

} // namespace dfdx
