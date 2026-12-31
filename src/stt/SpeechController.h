// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <cstdint>

namespace dfdx {

/**
 * @brief Lightweight, 100% CPU-only (0 MiB VRAM), offline Text-to-Speech controller.
 * - Linux: Piper TTS (neural PT-BR ONNX voice in <baseDir>/modelos/tts/) piped to pw-play/paplay/aplay,
 *          with automatic fallback to espeak-ng / spd-say.
 * - macOS: Native `say` command (preferring PT-BR voice Luciana when available).
 * Guarantees zero orphan audio processes on stop, chat switch, or application exit.
 */
class SpeechController : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool speaking READ speaking NOTIFY stateChanged)
    Q_PROPERTY(qint64 activeMessageId READ activeMessageId NOTIFY stateChanged)
    Q_PROPERTY(QString backendName READ backendName NOTIFY stateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged)

public:
    explicit SpeechController(AppSettings* settings, QObject* parent = nullptr);
    ~SpeechController() override;

    bool speaking() const { return m_speaking; }
    qint64 activeMessageId() const { return m_activeMessageId; }
    QString backendName() const { return m_backendName; }
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void toggleSpeak(qint64 messageId, const QString& markdownText);
    Q_INVOKABLE void speak(qint64 messageId, const QString& markdownText);
    Q_INVOKABLE void stop();

    static QString cleanMarkdownForSpeech(const QString& markdown);

    // Deterministic hook for unit tests (no audio hardware required)
    void setCustomTestCommand(const QString& program, const QStringList& args);
    qint64 activeProcessPid() const;

signals:
    void stateChanged();

private:
    struct BackendSpec {
        QString name;
        bool usePipe = false;
        QString synthExe;
        QStringList synthArgs;
        QString playerExe;
        QStringList playerArgs;
    };

    BackendSpec resolveBackend() const;
    QString resolvePiperBinary() const;
    QString resolvePiperVoiceModel() const;
    QString resolveAudioPlayer(QStringList& argsOut) const;
    void terminateProcessCleanly(QProcess*& proc);
    void handleFinished(uint64_t gen);

    AppSettings* m_settings = nullptr;
    QProcess* m_synthProc = nullptr;
    QProcess* m_playerProc = nullptr;
    bool m_speaking = false;
    qint64 m_activeMessageId = 0;
    QString m_backendName;
    QString m_lastError;
    uint64_t m_generation = 0;

    bool m_hasCustomTestCmd = false;
    QString m_customTestProgram;
    QStringList m_customTestArgs;
};

} // namespace dfdx
