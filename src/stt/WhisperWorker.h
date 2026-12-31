// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "stt/AudioRecorder.h"

#include <QObject>
#include <QProcess>
#include <QTimer>

namespace dfdx {

/**
 * @brief On-demand CPU-only whisper.cpp STT worker (0 MiB VRAM, 0 MiB idle RAM).
 * Launches whisper-cli only for the duration of transcription and exits immediately
 * afterwards (or after configurable unload timeout, default 0s), releasing all memory.
 */
class WhisperWorker : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString state READ state NOTIFY stateChanged) // "idle" | "recording" | "transcribing" | "installing"
    Q_PROPERTY(double audioLevel READ audioLevel NOTIFY audioLevelChanged)
    Q_PROPERTY(QVariantList inputDevices READ inputDevices NOTIFY devicesChanged)
    Q_PROPERTY(bool binaryAvailable READ binaryAvailable NOTIFY availabilityChanged)
    Q_PROPERTY(bool modelAvailable READ modelAvailable NOTIFY availabilityChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(bool workerProcessRunning READ workerProcessRunning NOTIFY stateChanged)

public:
    explicit WhisperWorker(AppSettings* settings, QObject* parent = nullptr);
    ~WhisperWorker() override;

    QString state() const { return m_state; }
    double audioLevel() const { return m_recorder.audioLevel(); }
    QVariantList inputDevices() const { return m_recorder.inputDevices(); }
    bool binaryAvailable() const;
    bool modelAvailable() const;
    QString statusMessage() const { return m_statusMessage; }
    bool workerProcessRunning() const { return m_proc != nullptr && m_proc->state() != QProcess::NotRunning; }

    // Allow overriding for unit tests
    void setOverrideCommand(const QString& binaryPath, const QString& modelPath);

    Q_INVOKABLE void refreshStatus();
    Q_INVOKABLE void startRecording();
    Q_INVOKABLE void stopAndTranscribe();
    Q_INVOKABLE void toggleRecording();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void transcribeWavFile(const QString& wavPath, bool deleteAfter = true);
    Q_INVOKABLE void installWhisperCpu();

signals:
    void stateChanged();
    void audioLevelChanged();
    void devicesChanged();
    void availabilityChanged();
    void statusMessageChanged();
    void transcriptReady(const QString& text);
    void transcriptionError(const QString& error);
    void installOutput(const QString& line);

private:
    void setState(const QString& s);
    void setStatusMessage(const QString& msg);
    void cleanupProcess();

    AppSettings* m_settings = nullptr;
    AudioRecorder m_recorder;
    QProcess* m_proc = nullptr;
    QProcess* m_installProc = nullptr;
    QString m_state = QStringLiteral("idle");
    QString m_statusMessage;
    QString m_currentWav;
    bool m_deleteWavAfter = true;
    QString m_overrideBin;
    QString m_overrideModel;
};

} // namespace dfdx
