// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "stt/AudioRecorder.h"

#include <QAudioFormat>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>
#include <QVariantMap>
#include <cmath>
#include <cstring>

namespace dfdx {

class AudioCaptureBuffer final : public QIODevice {
public:
    explicit AudioCaptureBuffer(AudioRecorder* owner)
        : QIODevice(owner)
        , m_owner(owner)
    {
        open(QIODevice::WriteOnly);
    }

    qint64 readData(char*, qint64) override { return 0; }
    qint64 writeData(const char* data, qint64 len) override
    {
        m_owner->handlePcmChunk(data, len);
        return len;
    }

private:
    AudioRecorder* m_owner;
};

AudioRecorder::AudioRecorder(QObject* parent)
    : QObject(parent)
{
}

AudioRecorder::~AudioRecorder()
{
    abort();
}

QVariantList AudioRecorder::inputDevices() const
{
    QVariantList list;
    const auto devs = QMediaDevices::audioInputs();
    for (const auto& d : devs) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), QString::fromLatin1(d.id().toBase64()));
        map.insert(QStringLiteral("description"), d.description());
        map.insert(QStringLiteral("isDefault"), d == QMediaDevices::defaultAudioInput());
        list.append(map);
    }
    return list;
}

void AudioRecorder::refreshDevices()
{
    emit devicesChanged();
}

bool AudioRecorder::start(const QString& wavOutputPath, const QString& preferredDeviceId)
{
    abort();
    m_lastError.clear();

    QAudioDevice chosen = QMediaDevices::defaultAudioInput();
    if (!preferredDeviceId.isEmpty()) {
        const QByteArray targetId = QByteArray::fromBase64(preferredDeviceId.toLatin1());
        for (const auto& d : QMediaDevices::audioInputs()) {
            if (d.id() == targetId) {
                chosen = d;
                break;
            }
        }
    }

    if (chosen.isNull()) {
        m_lastError = QStringLiteral("Nenhum microfone encontrado.");
        return false;
    }

    QAudioFormat fmt;
    fmt.setSampleRate(16000);
    fmt.setChannelCount(1);
    fmt.setSampleFormat(QAudioFormat::Int16);

    if (!chosen.isFormatSupported(fmt)) {
        m_lastError = QStringLiteral("Formato PCM 16kHz mono não suportado pelo dispositivo selecionado.");
        return false;
    }

    QDir().mkpath(QFileInfo(wavOutputPath).absolutePath());
    m_wavPath = wavOutputPath;
    m_wavFile.setFileName(m_wavPath);
    if (!m_wavFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_lastError = QStringLiteral("Falha ao abrir WAV temporário: %1").arg(m_wavPath);
        return false;
    }

    // Write placeholder 44-byte WAV header
    const QByteArray zeroHeader(44, '\0');
    m_wavFile.write(zeroHeader);
    m_pcmBytesWritten = 0;

    m_source = new QAudioSource(chosen, fmt, this);
    m_buffer = new AudioCaptureBuffer(this);
    m_source->start(m_buffer);

    if (m_source->error() != QAudio::NoError) {
        m_lastError = QStringLiteral("Erro ao iniciar gravação de áudio.");
        abort();
        return false;
    }

    m_recording = true;
    m_audioLevel = 0.0;
    emit recordingChanged();
    emit audioLevelChanged();
    return true;
}

void AudioRecorder::handlePcmChunk(const char* data, qint64 len)
{
    if (!m_recording || len <= 0) return;

    m_wavFile.write(data, len);
    m_pcmBytesWritten += static_cast<quint32>(len);

    // Compute RMS on Int16 samples
    const int samples = static_cast<int>(len / 2);
    if (samples > 0) {
        double sumSq = 0.0;
        for (int i = 0; i < samples; ++i) {
            qint16 s = 0;
            std::memcpy(&s, data + i * 2, 2);
            const double norm = static_cast<double>(s) / 32768.0;
            sumSq += norm * norm;
        }
        const double rms = std::sqrt(sumSq / static_cast<double>(samples));
        // Scale gently for speech visibility
        m_audioLevel = qBound(0.0, rms * 4.5, 1.0);
        emit audioLevelChanged();
        emit levelSample(m_audioLevel);
    }
}

bool AudioRecorder::writeWavHeader(QFile& f, quint32 dataBytes)
{
    if (!f.seek(0)) return false;
    QDataStream out(&f);
    out.setByteOrder(QDataStream::LittleEndian);

    out.writeRawData("RIFF", 4);
    out << static_cast<quint32>(36 + dataBytes);
    out.writeRawData("WAVE", 4);
    out.writeRawData("fmt ", 4);
    out << static_cast<quint32>(16);     // PCM chunk size
    out << static_cast<quint16>(1);      // PCM format
    out << static_cast<quint16>(1);      // mono
    out << static_cast<quint32>(16000);  // sample rate
    out << static_cast<quint32>(32000);  // byte rate = 16000 * 1 * 2
    out << static_cast<quint16>(2);      // block align
    out << static_cast<quint16>(16);     // bits per sample
    out.writeRawData("data", 4);
    out << dataBytes;
    return true;
}

QString AudioRecorder::stop()
{
    if (!m_recording) return QString();
    m_recording = false;

    if (m_source) {
        m_source->stop();
        delete m_source;
        m_source = nullptr;
    }
    if (m_buffer) {
        delete m_buffer;
        m_buffer = nullptr;
    }

    if (m_wavFile.isOpen()) {
        writeWavHeader(m_wavFile, m_pcmBytesWritten);
        m_wavFile.flush();
        m_wavFile.close();
    }

    m_audioLevel = 0.0;
    emit audioLevelChanged();
    emit recordingChanged();
    return m_wavPath;
}

void AudioRecorder::abort()
{
    const QString path = m_wavPath;
    if (m_recording) {
        stop();
    } else {
        if (m_source) { m_source->stop(); delete m_source; m_source = nullptr; }
        if (m_buffer) { delete m_buffer; m_buffer = nullptr; }
        if (m_wavFile.isOpen()) m_wavFile.close();
    }
    if (!path.isEmpty()) {
        QFile::remove(path);
    }
}

} // namespace dfdx
