// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "stt/WhisperWorker.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>

namespace dfdx {

WhisperWorker::WhisperWorker(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    connect(&m_recorder, &AudioRecorder::audioLevelChanged, this, &WhisperWorker::audioLevelChanged);
    connect(&m_recorder, &AudioRecorder::devicesChanged, this, &WhisperWorker::devicesChanged);
    connect(m_settings, &AppSettings::settingsChanged, this, &WhisperWorker::availabilityChanged);
}

WhisperWorker::~WhisperWorker()
{
    cancel();
}

bool WhisperWorker::binaryAvailable() const
{
    const QString p = m_overrideBin.isEmpty() ? m_settings->whisperBinaryPath() : m_overrideBin;
    return QFileInfo::exists(p) && QFileInfo(p).isExecutable();
}

bool WhisperWorker::modelAvailable() const
{
    const QString p = m_overrideModel.isEmpty() ? m_settings->whisperModelPath() : m_overrideModel;
    return QFileInfo::exists(p) && QFileInfo(p).size() > 0;
}

void WhisperWorker::setOverrideCommand(const QString& binaryPath, const QString& modelPath)
{
    m_overrideBin = binaryPath;
    m_overrideModel = modelPath;
    emit availabilityChanged();
}

void WhisperWorker::refreshStatus()
{
    m_recorder.refreshDevices();
    emit availabilityChanged();
}

void WhisperWorker::setState(const QString& s)
{
    if (m_state == s) return;
    m_state = s;
    emit stateChanged();
}

void WhisperWorker::setStatusMessage(const QString& msg)
{
    m_statusMessage = msg;
    emit statusMessageChanged();
}

void WhisperWorker::startRecording()
{
    if (m_state != QStringLiteral("idle")) return;
    if (!binaryAvailable() || !modelAvailable()) {
        const QString err = QStringLiteral("whisper.cpp ou modelo não encontrado em %1. Instale nas Configurações.")
                                .arg(m_settings->sttDir());
        setStatusMessage(err);
        emit transcriptionError(err);
        return;
    }

    const QString wav = m_settings->sttDir()
                        + QStringLiteral("/rec_%1.wav").arg(QDateTime::currentMSecsSinceEpoch());
    if (!m_recorder.start(wav, m_settings->sttDeviceId())) {
        setStatusMessage(m_recorder.lastError());
        emit transcriptionError(m_recorder.lastError());
        return;
    }
    setStatusMessage(QStringLiteral("Gravando áudio (CPU STT)..."));
    setState(QStringLiteral("recording"));
}

void WhisperWorker::stopAndTranscribe()
{
    if (m_state != QStringLiteral("recording")) return;
    const QString wav = m_recorder.stop();
    if (wav.isEmpty() || !QFileInfo::exists(wav) || QFileInfo(wav).size() <= 44) {
        if (!wav.isEmpty()) QFile::remove(wav);
        setState(QStringLiteral("idle"));
        setStatusMessage(QStringLiteral("Áudio muito curto."));
        return;
    }
    transcribeWavFile(wav, true);
}

void WhisperWorker::toggleRecording()
{
    if (m_state == QStringLiteral("idle")) {
        startRecording();
    } else if (m_state == QStringLiteral("recording")) {
        stopAndTranscribe();
    }
}

void WhisperWorker::transcribeWavFile(const QString& wavPath, bool deleteAfter)
{
    cleanupProcess();

    const QString bin = m_overrideBin.isEmpty() ? m_settings->whisperBinaryPath() : m_overrideBin;
    const QString model = m_overrideModel.isEmpty() ? m_settings->whisperModelPath() : m_overrideModel;
    if (!QFileInfo::exists(bin) || !QFileInfo::exists(model)) {
        if (deleteAfter) QFile::remove(wavPath);
        setState(QStringLiteral("idle"));
        const QString err = QStringLiteral("Binário whisper-cli ou modelo ausente.");
        setStatusMessage(err);
        emit transcriptionError(err);
        return;
    }

    m_currentWav = wavPath;
    m_deleteWavAfter = deleteAfter;
    setState(QStringLiteral("transcribing"));
    setStatusMessage(QStringLiteral("Transcrevendo em CPU (0 MiB VRAM)..."));

    const int threads = qBound(1, QThread::idealThreadCount() / 2, 12);
    const QString lang = m_settings->sttLanguage().trimmed().isEmpty()
        ? QStringLiteral("pt")
        : m_settings->sttLanguage().trimmed();

    QStringList args;
    args << QStringLiteral("-m") << model
         << QStringLiteral("-f") << wavPath
         << QStringLiteral("-l") << lang
         << QStringLiteral("--no-timestamps")
         << QStringLiteral("-nt")
         << QStringLiteral("-t") << QString::number(threads);

    m_proc = new QProcess(this);
    // Ensure zero GPU usage even if CUDA libs exist on system
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("CUDA_VISIBLE_DEVICES"), QString());
    m_proc->setProcessEnvironment(env);

    connect(m_proc, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        QByteArray outBytes;
        QByteArray errBytes;
        if (m_proc) {
            outBytes = m_proc->readAllStandardOutput();
            errBytes = m_proc->readAllStandardError();
        }

        const QString wavToClean = m_currentWav;
        const bool shouldDelete = m_deleteWavAfter;
        m_currentWav.clear();

        // Immediate unload: destroy QProcess right away so OS reclaims all RSS
        cleanupProcess();
        if (shouldDelete && !wavToClean.isEmpty()) {
            QFile::remove(wavToClean);
        }

        setState(QStringLiteral("idle"));

        if (status == QProcess::CrashExit || exitCode != 0) {
            const QString msg = QStringLiteral("whisper-cli falhou (código %1): %2")
                                    .arg(exitCode)
                                    .arg(QString::fromUtf8(errBytes).trimmed());
            setStatusMessage(msg);
            emit transcriptionError(msg);
            return;
        }

        const QString text = QString::fromUtf8(outBytes).trimmed();
        setStatusMessage(text.isEmpty() ? QStringLiteral("Nenhuma fala detectada.") : QStringLiteral("Transcrição concluída (RAM liberada)."));
        if (!text.isEmpty()) {
            emit transcriptReady(text);
        }
    });

    m_proc->start(bin, args);
}

void WhisperWorker::cleanupProcess()
{
    if (m_proc) {
        if (m_proc->state() != QProcess::NotRunning) {
            m_proc->kill();
            m_proc->waitForFinished(1000);
        }
        m_proc->deleteLater();
        m_proc = nullptr;
    }
}

void WhisperWorker::cancel()
{
    if (m_state == QStringLiteral("recording")) {
        m_recorder.abort();
    }
    cleanupProcess();
    if (m_deleteWavAfter && !m_currentWav.isEmpty()) {
        QFile::remove(m_currentWav);
        m_currentWav.clear();
    }
    setState(QStringLiteral("idle"));
}

void WhisperWorker::installWhisperCpu()
{
    if (m_installProc && m_installProc->state() != QProcess::NotRunning) return;
    const QString script = m_settings->repoDir() + QStringLiteral("/scripts/setup-whisper-cpu.sh");
    if (!QFileInfo::exists(script)) {
        emit transcriptionError(QStringLiteral("Script não encontrado: %1").arg(script));
        return;
    }

    setState(QStringLiteral("installing"));
    setStatusMessage(QStringLiteral("Compilando whisper.cpp em CPU (AVX2/AVX-512) e baixando modelo..."));

    m_installProc = new QProcess(this);
    m_installProc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_installProc, &QProcess::readyReadStandardOutput, this, [this]() {
        if (!m_installProc) return;
        const QString txt = QString::fromUtf8(m_installProc->readAllStandardOutput());
        emit installOutput(txt);
    });
    connect(m_installProc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (m_installProc) {
            m_installProc->deleteLater();
            m_installProc = nullptr;
        }
        setState(QStringLiteral("idle"));
        emit availabilityChanged();
        setStatusMessage(code == 0
            ? QStringLiteral("whisper.cpp (CPU) e modelo prontos!")
            : QStringLiteral("Instalação do whisper.cpp falhou (código %1).").arg(code));
    });

    m_installProc->start(QStringLiteral("/bin/bash"), {script, m_settings->sttDir(), m_settings->sttModel()});
}

} // namespace dfdx
