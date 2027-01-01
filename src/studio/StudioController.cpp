// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "studio/StudioController.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>

namespace dfdx {

StudioController::StudioController(AppSettings* settings, HubClient* hub, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_hub(hub)
{
    m_pollTimer.setInterval(800);
    connect(&m_pollTimer, &QTimer::timeout, this, [this]() {
        if (!m_busy || m_waitingForSwitch) return;
        if (m_activeJobKind == QStringLiteral("music")) {
            pollMusicJob();
        } else {
            pollSdJob();
        }
    });

    m_switchWaitTimer.setInterval(1200);
    connect(&m_switchWaitTimer, &QTimer::timeout, this, &StudioController::pollSwitchReady);

    m_timeoutTimer.setSingleShot(true);
    connect(&m_timeoutTimer, &QTimer::timeout, this, [this]() {
        if (!m_busy) return;
        if (m_activeReply) {
            m_activeReply->abort();
        }
        finishJob(false, QStringLiteral("Tempo limite excedido"),
                  QStringLiteral("A operação demorou demais sem resposta do motor. Verifique os logs e tente novamente."));
    });

    m_elapsedTimerUi.setInterval(250);
    connect(&m_elapsedTimerUi, &QTimer::timeout, this, [this]() {
        if (m_busy) {
            m_elapsedMs = static_cast<int>(m_elapsed.elapsed());
            emit jobChanged();
        }
    });

    if (m_settings) {
        connect(m_settings, &AppSettings::settingsChanged, this, &StudioController::refreshHistory);
    }

    refreshHistory();
}

QStringList StudioController::imageProfilesForMode(const QString& mode)
{
    if (mode == QStringLiteral("edit")) {
        return {QStringLiteral("flux-klein")};
    }
    return {QStringLiteral("z-image-turbo"), QStringLiteral("flux-klein")};
}

QString StudioController::normalizeImageProfileForMode(const QString& mode, const QString& profile)
{
    const QStringList allowed = imageProfilesForMode(mode);
    if (allowed.contains(profile)) return profile;
    return allowed.first();
}

QString StudioController::negativePromptPreset(const QString& presetId)
{
    if (presetId == QStringLiteral("quality")) {
        return QStringLiteral("blurry, low quality, worst quality, jpeg artifacts, watermark, deformed, distorted text");
    }
    if (presetId == QStringLiteral("no3d")) {
        return QStringLiteral("plastic skin, overly glossy 3d render, toy look, oversaturated, cgi");
    }
    return QString();
}

QStringList StudioController::musicStyleChips()
{
    return {
        QStringLiteral("Synthwave"),
        QStringLiteral("Lo-Fi"),
        QStringLiteral("Rock/Gamer"),
        QStringLiteral("Épico/Cinemático"),
        QStringLiteral("Suspense"),
        QStringLiteral("Eletrônica"),
        QStringLiteral("Acústico"),
        QStringLiteral("Jazz"),
        QStringLiteral("DnB"),
        QStringLiteral("House")
    };
}

QVariantList StudioController::sfxCategoryChips()
{
    auto mk = [](const QString& label, const QString& prompt, double seconds) {
        QVariantMap m;
        m.insert(QStringLiteral("label"), label);
        m.insert(QStringLiteral("prompt"), prompt);
        m.insert(QStringLiteral("seconds"), seconds);
        return QVariant(m);
    };
    return {
        mk(QStringLiteral("Whoosh / Transição"), QStringLiteral("cinematic fast deep whoosh transition sound effect, clean studio foley"), 2.5),
        mk(QStringLiteral("UI / Clique / Pop"), QStringLiteral("crisp clean modern UI pop and soft digital click notification sound, dry studio"), 1.5),
        mk(QStringLiteral("Papel / Foley"), QStringLiteral("crisp paper page flip and light cardboard handling foley, close mic studio recording"), 3.0),
        mk(QStringLiteral("Impacto / Hit"), QStringLiteral("deep cinematic sub bass impact hit with punchy transient, clean studio mix"), 3.0),
        mk(QStringLiteral("Riser / Tensão"), QStringLiteral("cinematic tension riser sweep building smoothly to a sharp cutoff, dramatic trailer"), 5.0),
        mk(QStringLiteral("Glitch / Tech"), QStringLiteral("short futuristic digital glitch stutter and sci-fi HUD beep transition, clean audio"), 2.5),
        mk(QStringLiteral("Câmera / Tape"), QStringLiteral("mechanical DSLR camera shutter click and vintage cassette tape rewind stop, close mic"), 3.0),
        mk(QStringLiteral("Ambiente"), QStringLiteral("subtle cozy night rain on window glass with distant soft city room tone, clean ambience"), 10.0)
    };
}

QVariantList StudioController::voiceDesignPresets()
{
    auto mk = [](const QString& label, const QString& instruct, const QString& sampleText) {
        QVariantMap m;
        m.insert(QStringLiteral("label"), label);
        m.insert(QStringLiteral("instruct"), instruct);
        m.insert(QStringLiteral("sampleText"), sampleText);
        return QVariant(m);
    };
    return {
        mk(QStringLiteral("Narrador YouTube energético"),
           QStringLiteral("Voz masculina jovem-adulta em português brasileiro, timbre grave e envolvente, dicção cristalina, ritmo energético de apresentador de tecnologia no YouTube, tom confiante e carismático."),
           QStringLiteral("Fala pessoal, bem-vindos de volta! Hoje vamos testar uma tecnologia incrível rodando cem por cento local no nosso PC.")),
        mk(QStringLiteral("Documentário grave e calmo"),
           QStringLiteral("Voz masculina madura, timbre muito grave e aveludado, ritmo pausado e contemplativo de narrador de documentário cinematográfico, tom sério, calmo e profundo."),
           QStringLiteral("Nas profundezas do oceano, longe da luz solar, um mundo silencioso permanece intacto há milhões de anos.")),
        mk(QStringLiteral("Personagem dramático"),
           QStringLiteral("Voz expressiva de personagem de jogo RPG em português brasileiro, timbre firme e emotivo, dicção teatral com intensidade dramática e urgência contida."),
           QStringLiteral("Não há mais tempo para hesitar! Se a barreira cair antes do amanhecer, o vale inteiro será engolido pela tempestade.")),
        mk(QStringLiteral("Apresentadora acolhedora"),
           QStringLiteral("Voz feminina jovem-adulta em português brasileiro, timbre suave, quente e acolhedor, ritmo natural e fluido, sorriso audível na fala, ótima para tutoriais e podcasts."),
           QStringLiteral("Que bom ter você por aqui! Vamos construir esse projeto passo a passo, de um jeito simples, organizado e sem complicação.")),
        mk(QStringLiteral("Vilão sombrio"),
           QStringLiteral("Voz masculina rouca e ameaçadora, timbre baixo e calculista, pausas deliberadas e tom irônico de antagonista cinematográfico."),
           QStringLiteral("Você realmente acreditou que poderia mudar o destino dessa cidade? O jogo apenas começou."))
    };
}

QStringList StudioController::voiceLanguages()
{
    return {
        QStringLiteral("Portuguese"),
        QStringLiteral("English"),
        QStringLiteral("Spanish"),
        QStringLiteral("French"),
        QStringLiteral("German"),
        QStringLiteral("Italian"),
        QStringLiteral("Japanese"),
        QStringLiteral("Korean"),
        QStringLiteral("Chinese"),
        QStringLiteral("Russian"),
        QStringLiteral("Auto")
    };
}

int StudioController::alignWanFrames(int requested)
{
    const int clamped = qMax(5, requested);
    const int rem = (clamped - 1) % 4;
    return rem == 0 ? clamped : (clamped + (4 - rem));
}

QString StudioController::outputDirFor(const QString& kind) const
{
    QString path;
    if (kind == QStringLiteral("image") || kind == QStringLiteral("imagens")) {
        path = m_settings ? m_settings->studioImageOutDir() : QStringLiteral("/mnt/jogos/IA Local/exports/imagens");
    } else if (kind == QStringLiteral("video") || kind == QStringLiteral("videos")) {
        path = m_settings ? m_settings->studioVideoOutDir() : QStringLiteral("/mnt/jogos/IA Local/exports/videos");
    } else if (kind == QStringLiteral("sfx")) {
        path = m_settings ? m_settings->studioSfxOutDir() : QStringLiteral("/mnt/jogos/IA Local/exports/sfx");
    } else if (kind == QStringLiteral("voz") || kind == QStringLiteral("voice")) {
        path = m_settings ? m_settings->studioVoiceOutDir() : QStringLiteral("/mnt/jogos/IA Local/exports/voz");
    } else {
        path = m_settings ? m_settings->studioMusicOutDir() : QStringLiteral("/mnt/jogos/IA Local/exports/musicas");
    }
    QDir().mkpath(path);
    return path;
}

QString StudioController::encodeFileToDataUrl(const QString& filePath) const
{
    if (filePath.trimmed().isEmpty()) return QString();
    QString cleanPath = filePath.trimmed();
    if (cleanPath.startsWith(QStringLiteral("file://"))) {
        cleanPath = QUrl(cleanPath).toLocalFile();
    }
    QFile f(cleanPath);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    const QMimeDatabase db;
    const QString mime = db.mimeTypeForFile(cleanPath).name();
    return QStringLiteral("data:%1;base64,%2")
        .arg(mime.isEmpty() ? QStringLiteral("image/png") : mime,
             QString::fromLatin1(f.readAll().toBase64()));
}

QString StudioController::saveBase64File(const QString& kind, const QString& prefix, const QString& ext, const QString& b64) const
{
    QByteArray rawB64 = b64.toUtf8();
    const int comma = rawB64.indexOf(',');
    if (comma >= 0 && rawB64.left(comma).contains("base64")) {
        rawB64 = rawB64.mid(comma + 1);
    }
    const QByteArray bytes = QByteArray::fromBase64(rawB64);
    if (bytes.isEmpty()) return QString();

    const QString dir = outputDirFor(kind);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString safeExt = ext.trimmed().isEmpty() ? QStringLiteral("bin") : ext.trimmed().toLower();
    const QString fullPath = QStringLiteral("%1/%2_%3.%4").arg(dir, prefix, stamp, safeExt);
    QFile f(fullPath);
    if (!f.open(QIODevice::WriteOnly)) return QString();
    f.write(bytes);
    f.close();
    return fullPath;
}

QVariantList StudioController::scanHistory(const QString& kind, const QStringList& exts) const
{
    QDir dir(outputDirFor(kind));
    QStringList filters;
    for (const QString& e : exts) filters << QStringLiteral("*.") + e;
    const auto entries = dir.entryInfoList(filters, QDir::Files, QDir::Time);
    QVariantList out;
    const int limit = qMin(entries.size(), 24);
    for (int i = 0; i < limit; ++i) {
        const auto& fi = entries.at(i);
        QVariantMap m;
        m.insert(QStringLiteral("name"), fi.fileName());
        m.insert(QStringLiteral("path"), fi.absoluteFilePath());
        m.insert(QStringLiteral("url"), QUrl::fromLocalFile(fi.absoluteFilePath()).toString());
        m.insert(QStringLiteral("sizeKb"), qMax<qint64>(1, fi.size() / 1024));
        m.insert(QStringLiteral("modified"), fi.lastModified().toString(QStringLiteral("dd/MM HH:mm")));
        out.append(m);
    }
    return out;
}

void StudioController::refreshHistory()
{
    m_imageHistory = scanHistory(QStringLiteral("image"), {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp")});
    m_videoHistory = scanHistory(QStringLiteral("video"), {QStringLiteral("mp4"), QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("webp")});
    m_musicHistory = scanHistory(QStringLiteral("music"), {QStringLiteral("wav"), QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("opus"), QStringLiteral("aac")});
    m_sfxHistory = scanHistory(QStringLiteral("sfx"), {QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("mp3")});
    m_voiceHistory = scanHistory(QStringLiteral("voz"), {QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("mp3")});
    if ((m_lastImagePath.isEmpty() || !QFileInfo::exists(m_lastImagePath)) && !m_imageHistory.isEmpty()) {
        m_lastImagePath = m_imageHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    if ((m_lastVideoPath.isEmpty() || !QFileInfo::exists(m_lastVideoPath)) && !m_videoHistory.isEmpty()) {
        m_lastVideoPath = m_videoHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    if ((m_lastMusicPath.isEmpty() || !QFileInfo::exists(m_lastMusicPath)) && !m_musicHistory.isEmpty()) {
        m_lastMusicPath = m_musicHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    if ((m_lastSfxPath.isEmpty() || !QFileInfo::exists(m_lastSfxPath)) && !m_sfxHistory.isEmpty()) {
        m_lastSfxPath = m_sfxHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    if ((m_lastVoicePath.isEmpty() || !QFileInfo::exists(m_lastVoicePath)) && !m_voiceHistory.isEmpty()) {
        m_lastVoicePath = m_voiceHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    emit resultsChanged();
}

void StudioController::selectSfxFile(const QString& filePath)
{
    QString clean = filePath.trimmed();
    if (clean.startsWith(QStringLiteral("file://"))) {
        clean = QUrl(clean).toLocalFile();
    }
    if (clean.isEmpty() || !QFileInfo::exists(clean)) return;
    if (m_lastSfxPath != clean) {
        m_lastSfxPath = clean;
        emit resultsChanged();
    }
}

void StudioController::selectVoiceFile(const QString& filePath)
{
    QString clean = filePath.trimmed();
    if (clean.startsWith(QStringLiteral("file://"))) {
        clean = QUrl(clean).toLocalFile();
    }
    if (clean.isEmpty() || !QFileInfo::exists(clean)) return;
    if (m_lastVoicePath != clean) {
        m_lastVoicePath = clean;
        emit resultsChanged();
    }
}

void StudioController::refreshCapabilities()
{
    if (!m_hub) return;
    const QString url = m_hub->endpointForEngine(QStringLiteral("image")) + QStringLiteral("/sdcpp/v1/capabilities");
    QNetworkRequest req((QUrl(url)));
    req.setTransferTimeout(4000);
    auto* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return;
        const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
        QStringList samplers;
        for (const auto& s : obj.value(QStringLiteral("samplers")).toArray()) {
            const QString v = s.toString().trimmed();
            if (!v.isEmpty()) samplers.append(v);
        }
        QStringList schedulers;
        for (const auto& s : obj.value(QStringLiteral("schedulers")).toArray()) {
            const QString v = s.toString().trimmed();
            if (!v.isEmpty()) schedulers.append(v);
        }
        if (!samplers.isEmpty()) m_availableSamplers = samplers;
        if (!schedulers.isEmpty()) m_availableSchedulers = schedulers;
        emit capabilitiesChanged();
    });
}

QJsonObject StudioController::buildImagePayload(const QVariantMap& p) const
{
    QJsonObject o;
    const QString mode = p.value(QStringLiteral("mode"), QStringLiteral("generate")).toString();
    o.insert(QStringLiteral("prompt"), p.value(QStringLiteral("prompt")).toString());
    o.insert(QStringLiteral("negative_prompt"), p.value(QStringLiteral("negativePrompt")).toString());
    o.insert(QStringLiteral("width"), qBound(256, p.value(QStringLiteral("width"), 1280).toInt(), 2048));
    o.insert(QStringLiteral("height"), qBound(256, p.value(QStringLiteral("height"), 720).toInt(), 2048));
    o.insert(QStringLiteral("batch_count"), qBound(1, p.value(QStringLiteral("batchCount"), 1).toInt(), 4));
    o.insert(QStringLiteral("seed"), static_cast<qint64>(p.value(QStringLiteral("seed"), -1).toLongLong()));
    o.insert(QStringLiteral("strength"), qBound(0.1, p.value(QStringLiteral("strength"), 0.75).toDouble(), 1.0));

    const QString outFmt = p.value(QStringLiteral("outputFormat"), QStringLiteral("png")).toString().toLower();
    o.insert(QStringLiteral("output_format"), outFmt == QStringLiteral("jpg") ? QStringLiteral("jpeg") : outFmt);
    o.insert(QStringLiteral("output_compression"), 95);

    if (mode == QStringLiteral("edit")) {
        const QString src = p.value(QStringLiteral("sourceImagePath")).toString();
        const QString dataUrl = encodeFileToDataUrl(src);
        if (!dataUrl.isEmpty()) {
            o.insert(QStringLiteral("ref_images"), QJsonArray{dataUrl});
        }
    }

    QJsonObject guidance;
    guidance.insert(QStringLiteral("txt_cfg"), qBound(0.5, p.value(QStringLiteral("cfgScale"), 1.0).toDouble(), 20.0));
    guidance.insert(QStringLiteral("distilled_guidance"), 3.5);

    QJsonObject sample;
    sample.insert(QStringLiteral("sample_steps"), qBound(1, p.value(QStringLiteral("steps"), 8).toInt(), 80));
    sample.insert(QStringLiteral("sample_method"), p.value(QStringLiteral("sampler"), QStringLiteral("euler")).toString());
    sample.insert(QStringLiteral("scheduler"), p.value(QStringLiteral("scheduler"), QStringLiteral("discrete")).toString());
    sample.insert(QStringLiteral("guidance"), guidance);
    o.insert(QStringLiteral("sample_params"), sample);

    QJsonObject tiling;
    tiling.insert(QStringLiteral("enabled"), p.value(QStringLiteral("vaeTiling"), true).toBool());
    tiling.insert(QStringLiteral("temporal_tiling"), false);
    o.insert(QStringLiteral("vae_tiling_params"), tiling);

    o.insert(QStringLiteral("preview"), QStringLiteral("none"));
    return o;
}

QJsonObject StudioController::buildVideoPayload(const QVariantMap& p) const
{
    QJsonObject o;
    const QString mode = p.value(QStringLiteral("mode"), QStringLiteral("t2v")).toString();
    o.insert(QStringLiteral("prompt"), p.value(QStringLiteral("prompt")).toString());
    o.insert(QStringLiteral("negative_prompt"), p.value(QStringLiteral("negativePrompt")).toString());
    const int w = (qBound(256, p.value(QStringLiteral("width"), 832).toInt(), 1280) / 32) * 32;
    const int h = (qBound(256, p.value(QStringLiteral("height"), 480).toInt(), 768) / 32) * 32;
    o.insert(QStringLiteral("width"), w);
    o.insert(QStringLiteral("height"), h);
    o.insert(QStringLiteral("video_frames"), alignWanFrames(p.value(QStringLiteral("frames"), 33).toInt()));
    o.insert(QStringLiteral("fps"), qBound(8, p.value(QStringLiteral("fps"), 16).toInt(), 30));
    o.insert(QStringLiteral("seed"), static_cast<qint64>(p.value(QStringLiteral("seed"), -1).toLongLong()));
    o.insert(QStringLiteral("output_format"), p.value(QStringLiteral("outputFormat"), QStringLiteral("mp4")).toString().toLower());
    o.insert(QStringLiteral("output_compression"), 92);

    if (mode == QStringLiteral("i2v")) {
        const QString dataUrl = encodeFileToDataUrl(p.value(QStringLiteral("initImagePath")).toString());
        if (!dataUrl.isEmpty()) {
            o.insert(QStringLiteral("init_image"), dataUrl);
        }
    }

    QJsonObject guidance;
    guidance.insert(QStringLiteral("txt_cfg"), qBound(1.0, p.value(QStringLiteral("cfgScale"), 5.0).toDouble(), 15.0));

    QJsonObject sample;
    sample.insert(QStringLiteral("sample_steps"), qBound(4, p.value(QStringLiteral("steps"), 16).toInt(), 60));
    sample.insert(QStringLiteral("sample_method"), p.value(QStringLiteral("sampler"), QStringLiteral("euler")).toString());
    sample.insert(QStringLiteral("scheduler"), p.value(QStringLiteral("scheduler"), QStringLiteral("discrete")).toString());
    sample.insert(QStringLiteral("flow_shift"), p.value(QStringLiteral("flowShift"), 5.0).toDouble());
    sample.insert(QStringLiteral("guidance"), guidance);
    o.insert(QStringLiteral("sample_params"), sample);

    QJsonObject tiling;
    tiling.insert(QStringLiteral("enabled"), true);
    tiling.insert(QStringLiteral("temporal_tiling"), true);
    tiling.insert(QStringLiteral("extra_tiling_args"), QStringLiteral("temporal_decode_frames=1"));
    o.insert(QStringLiteral("vae_tiling_params"), tiling);

    o.insert(QStringLiteral("preview"), QStringLiteral("none"));
    return o;
}

QJsonObject StudioController::buildMusicPayload(const QVariantMap& p) const
{
    QJsonObject o;
    // 100% Instrumental & ACE-Step 1.5 XL-Turbo (4B) only
    o.insert(QStringLiteral("prompt"), p.value(QStringLiteral("prompt")).toString().trimmed());
    o.insert(QStringLiteral("lyrics"), QStringLiteral("[Instrumental]"));
    o.insert(QStringLiteral("thinking"), true);
    o.insert(QStringLiteral("model"), QStringLiteral("acestep-v15-xl-turbo"));

    const QString fmt = p.value(QStringLiteral("audioFormat"), QStringLiteral("wav")).toString().toLower();
    o.insert(QStringLiteral("audio_format"), fmt);

    const int dur = qBound(10, p.value(QStringLiteral("duration"), 30).toInt(), 240);
    o.insert(QStringLiteral("audio_duration"), static_cast<double>(dur));

    const int bpm = p.value(QStringLiteral("bpm"), 0).toInt();
    if (bpm >= 40 && bpm <= 240) {
        o.insert(QStringLiteral("bpm"), bpm);
    }

    const QString keyScale = p.value(QStringLiteral("keyScale")).toString().trimmed();
    if (!keyScale.isEmpty() && keyScale != QStringLiteral("Auto")) {
        o.insert(QStringLiteral("key_scale"), keyScale);
    }

    o.insert(QStringLiteral("inference_steps"), qBound(4, p.value(QStringLiteral("steps"), 8).toInt(), 64));
    o.insert(QStringLiteral("guidance_scale"), qBound(1.0, p.value(QStringLiteral("guidanceScale"), 7.0).toDouble(), 15.0));
    o.insert(QStringLiteral("lm_temperature"), qBound(0.1, p.value(QStringLiteral("temperature"), 0.85).toDouble(), 1.5));
    o.insert(QStringLiteral("batch_size"), qBound(1, p.value(QStringLiteral("batchSize"), 1).toInt(), 2));

    const qint64 seed = static_cast<qint64>(p.value(QStringLiteral("seed"), -1).toLongLong());
    const bool useRandom = seed < 0;
    o.insert(QStringLiteral("use_random_seed"), useRandom);
    o.insert(QStringLiteral("seed"), useRandom ? -1 : seed);
    return o;
}

QJsonObject StudioController::buildSfxPayload(const QVariantMap& p) const
{
    QJsonObject o;
    o.insert(QStringLiteral("prompt"), p.value(QStringLiteral("prompt")).toString().trimmed());
    o.insert(QStringLiteral("seconds"), qBound(1.0, p.value(QStringLiteral("seconds"), 3.0).toDouble(), 30.0));
    o.insert(QStringLiteral("num_inference_steps"), qBound(20, p.value(QStringLiteral("steps"), 50).toInt(), 100));
    o.insert(QStringLiteral("cfg_scale"), qBound(1.0, p.value(QStringLiteral("cfgScale"), 4.0).toDouble(), 15.0));
    o.insert(QStringLiteral("sigma_shift"), qBound(1.0, p.value(QStringLiteral("sigmaShift"), 5.0).toDouble(), 15.0));
    o.insert(QStringLiteral("seed"), static_cast<qint64>(p.value(QStringLiteral("seed"), -1).toLongLong()));
    o.insert(QStringLiteral("batch_size"), qBound(1, p.value(QStringLiteral("batchSize"), 1).toInt(), 4));
    o.insert(QStringLiteral("trim_silence"), p.value(QStringLiteral("trimSilence"), true).toBool());

    const QString outDir = p.value(QStringLiteral("outputDir")).toString().trimmed();
    if (!outDir.isEmpty()) {
        o.insert(QStringLiteral("output_dir"), outDir);
    } else if (!m_settings || m_settings->isLocalHostConnection()) {
        o.insert(QStringLiteral("output_dir"), outputDirFor(QStringLiteral("sfx")));
    }
    return o;
}

QJsonObject StudioController::buildVoiceDesignPayload(const QVariantMap& p) const
{
    QJsonObject o;
    o.insert(QStringLiteral("text"), p.value(QStringLiteral("text")).toString().trimmed());
    o.insert(QStringLiteral("instruct"), p.value(QStringLiteral("instruct")).toString().trimmed());
    const QString defLang = m_settings ? m_settings->voiceDefaultLanguage() : QStringLiteral("Portuguese");
    const QString lang = p.value(QStringLiteral("language"), defLang).toString().trimmed();
    o.insert(QStringLiteral("language"), lang.isEmpty() ? QStringLiteral("Portuguese") : lang);
    o.insert(QStringLiteral("seed"), static_cast<qint64>(p.value(QStringLiteral("seed"), -1).toLongLong()));
    const int defSr = m_settings ? m_settings->voiceDefaultSampleRate() : 48000;
    const int sr = p.value(QStringLiteral("sampleRate"), defSr).toInt();
    o.insert(QStringLiteral("sample_rate"), sr >= 44100 ? 48000 : 24000);

    const QString outDir = p.value(QStringLiteral("outputDir")).toString().trimmed();
    if (!outDir.isEmpty()) {
        o.insert(QStringLiteral("output_dir"), outDir);
    } else if (!m_settings || m_settings->isLocalHostConnection()) {
        o.insert(QStringLiteral("output_dir"), outputDirFor(QStringLiteral("voz")));
    }
    return o;
}

QJsonObject StudioController::buildVoiceClonePayload(const QVariantMap& p) const
{
    QJsonObject o;
    o.insert(QStringLiteral("text"), p.value(QStringLiteral("text")).toString().trimmed());
    const QString voiceId = p.value(QStringLiteral("voiceId")).toString().trimmed();
    if (!voiceId.isEmpty()) {
        o.insert(QStringLiteral("voice_id"), voiceId);
    }
    const QString refAudioPath = p.value(QStringLiteral("refAudioPath")).toString().trimmed();
    if (!refAudioPath.isEmpty()) {
        QString cleanPath = refAudioPath.startsWith(QStringLiteral("file://"))
            ? QUrl(refAudioPath).toLocalFile()
            : refAudioPath;
        QFile f(cleanPath);
        if (f.open(QIODevice::ReadOnly)) {
            o.insert(QStringLiteral("ref_audio_b64"), QString::fromLatin1(f.readAll().toBase64()));
            o.insert(QStringLiteral("ref_audio_filename"), QFileInfo(cleanPath).fileName());
        } else {
            o.insert(QStringLiteral("ref_audio_path"), cleanPath);
        }
    }
    o.insert(QStringLiteral("ref_text"), p.value(QStringLiteral("refText")).toString().trimmed());
    o.insert(QStringLiteral("x_vector_only_mode"), p.value(QStringLiteral("xVectorOnlyMode"), false).toBool());
    const QString defLang = m_settings ? m_settings->voiceDefaultLanguage() : QStringLiteral("Portuguese");
    const QString lang = p.value(QStringLiteral("language"), defLang).toString().trimmed();
    o.insert(QStringLiteral("language"), lang.isEmpty() ? QStringLiteral("Portuguese") : lang);
    o.insert(QStringLiteral("seed"), static_cast<qint64>(p.value(QStringLiteral("seed"), -1).toLongLong()));
    const int defSr = m_settings ? m_settings->voiceDefaultSampleRate() : 48000;
    const int sr = p.value(QStringLiteral("sampleRate"), defSr).toInt();
    o.insert(QStringLiteral("sample_rate"), sr >= 44100 ? 48000 : 24000);

    const QString outDir = p.value(QStringLiteral("outputDir")).toString().trimmed();
    if (!outDir.isEmpty()) {
        o.insert(QStringLiteral("output_dir"), outDir);
    } else if (!m_settings || m_settings->isLocalHostConnection()) {
        o.insert(QStringLiteral("output_dir"), outputDirFor(QStringLiteral("voz")));
    }
    return o;
}

bool StudioController::applyVoicesListJson(const QByteArray& jsonBytes)
{
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const auto arr = doc.object().value(QStringLiteral("voices")).toArray();
    QVariantList items;
    for (const auto& v : arr) {
        items.append(v.toObject().toVariantMap());
    }
    m_savedVoices = items;
    m_voicesLoading = false;
    emit voicesChanged();
    return true;
}

QString StudioController::voiceEndpoint() const
{
    if (m_hub) {
        return m_hub->endpointForEngine(QStringLiteral("voz"));
    }
    if (m_settings && !m_settings->voiceApiUrl().trimmed().isEmpty()) {
        QString u = m_settings->voiceApiUrl().trimmed();
        while (u.endsWith(QLatin1Char('/'))) u.chop(1);
        return u;
    }
    return QStringLiteral("http://127.0.0.1:8003");
}

static QString friendlyProfileLabel(const QString& engine, const QString& profile)
{
    if (engine == QStringLiteral("video")) return QStringLiteral("Wan 2.2 TI2V-5B");
    if (engine == QStringLiteral("music")) return QStringLiteral("ACE-Step 1.5 XL (4B)");
    if (engine == QStringLiteral("sfx")) return QStringLiteral("MOSS-SoundEffect v2.0");
    if (engine == QStringLiteral("voz") || engine == QStringLiteral("voice")) return QStringLiteral("Qwen3-TTS 1.7B");
    return (profile == QStringLiteral("flux-klein")) ? QStringLiteral("FLUX Klein") : QStringLiteral("Z-Image-Turbo");
}

void StudioController::beginWithAutoSwitch(const QString& kind, const QString& neededEngine, const QString& neededProfile, const QVariantMap& params)
{
    m_activeJobKind = kind;
    m_pendingEngine = neededEngine;
    m_pendingProfile = neededProfile;
    m_pendingParams = params;
    m_pollFailures = 0;
    m_lastError.clear();
    m_jobProgress = 0.0;
    m_busy = true;
    m_elapsed.restart();
    m_elapsedMs = 0;
    m_elapsedTimerUi.start();

    const bool alreadyReady = m_hub && m_hub->reachable()
        && m_hub->activeEngine() == neededEngine
        && m_hub->activeHealthy()
        && (neededEngine != QStringLiteral("image") || m_hub->activeProfile() == neededProfile);

    if (alreadyReady || !m_hub || !m_hub->reachable()) {
        m_waitingForSwitch = false;
        emit jobChanged();
        dispatchPendingJob();
        return;
    }

    // Automatically switch engine via dfdx047-hub before dispatching
    m_waitingForSwitch = true;
    m_switchTicks = 0;
    m_jobStatusText = QStringLiteral("Iniciando %1...").arg(friendlyProfileLabel(neededEngine, neededProfile));
    emit jobChanged();
    m_timeoutTimer.start(130000);
    m_hub->switchEngine(neededEngine, neededProfile);
    m_switchWaitTimer.start();
}

void StudioController::pollSwitchReady()
{
    if (!m_busy || !m_waitingForSwitch) {
        m_switchWaitTimer.stop();
        return;
    }
    ++m_switchTicks;
    if (!m_hub || !m_hub->reachable()) {
        finishJob(false, QStringLiteral("Hub inacessível"), QStringLiteral("Não foi possível comunicar com o dfdx047-hub para trocar de motor."));
        return;
    }
    const bool ready = (m_hub->activeEngine() == m_pendingEngine)
        && m_hub->activeHealthy()
        && (m_pendingEngine != QStringLiteral("image") || m_hub->activeProfile() == m_pendingProfile);

    if (ready) {
        m_switchWaitTimer.stop();
        m_waitingForSwitch = false;
        m_jobStatusText = QStringLiteral("Motor pronto · enviando tarefa...");
        emit jobChanged();
        dispatchPendingJob();
        return;
    }

    if (!m_hub->lastError().isEmpty() && !m_hub->busy() && !m_hub->switching() && m_switchTicks > 3) {
        finishJob(false, QStringLiteral("Falha ao iniciar motor"), m_hub->lastError());
        return;
    }

    if (m_switchTicks > 100) {
        finishJob(false, QStringLiteral("Timeout ao iniciar motor"),
                  QStringLiteral("O motor %1 não respondeu a tempo.").arg(friendlyProfileLabel(m_pendingEngine, m_pendingProfile)));
        return;
    }
    m_hub->refreshStatus();
}

void StudioController::dispatchPendingJob()
{
    if (m_activeJobKind == QStringLiteral("image")) dispatchImageJob(m_pendingParams);
    else if (m_activeJobKind == QStringLiteral("video")) dispatchVideoJob(m_pendingParams);
    else if (m_activeJobKind == QStringLiteral("music")) dispatchMusicJob(m_pendingParams);
    else if (m_activeJobKind == QStringLiteral("sfx")) dispatchSfxJob(m_pendingParams);
    else if (m_activeJobKind == QStringLiteral("voice_design")) dispatchVoiceDesignJob(m_pendingParams);
    else if (m_activeJobKind == QStringLiteral("voice_clone")) dispatchVoiceCloneJob(m_pendingParams);
}

void StudioController::generateImage(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Prompt vazio"), QStringLiteral("Digite uma descrição para gerar ou editar a imagem."));
        return;
    }
    QVariantMap clean = params;
    const QString mode = clean.value(QStringLiteral("mode"), QStringLiteral("generate")).toString();
    const QString rawProfile = clean.value(QStringLiteral("profile"), QStringLiteral("z-image-turbo")).toString();
    const QString profile = normalizeImageProfileForMode(mode, rawProfile);
    clean.insert(QStringLiteral("profile"), profile);

    if (mode == QStringLiteral("edit")) {
        const QString src = clean.value(QStringLiteral("sourceImagePath")).toString().trimmed();
        if (src.isEmpty() || !QFileInfo::exists(src.startsWith(QStringLiteral("file://")) ? QUrl(src).toLocalFile() : src)) {
            finishJob(false, QStringLiteral("Imagem base ausente"), QStringLiteral("Selecione ou arraste uma imagem base para editar."));
            return;
        }
    }
    beginWithAutoSwitch(QStringLiteral("image"), QStringLiteral("image"), profile, clean);
}

void StudioController::generateVideo(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Prompt vazio"), QStringLiteral("Digite uma descrição para gerar o vídeo."));
        return;
    }
    if (params.value(QStringLiteral("mode")).toString() == QStringLiteral("i2v")) {
        const QString src = params.value(QStringLiteral("initImagePath")).toString().trimmed();
        if (src.isEmpty() || !QFileInfo::exists(src.startsWith(QStringLiteral("file://")) ? QUrl(src).toLocalFile() : src)) {
            finishJob(false, QStringLiteral("Imagem inicial ausente"), QStringLiteral("Selecione ou arraste uma imagem inicial para I2V."));
            return;
        }
    }
    beginWithAutoSwitch(QStringLiteral("video"), QStringLiteral("video"), QStringLiteral("wan22"), params);
}

void StudioController::generateMusic(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Descrição vazia"), QStringLiteral("Descreva o estilo/clima musical ou selecione um chip."));
        return;
    }
    beginWithAutoSwitch(QStringLiteral("music"), QStringLiteral("music"), QStringLiteral("acestep-xl"), params);
}

void StudioController::generateSfx(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Prompt vazio"), QStringLiteral("Descreva o efeito sonoro ou clique em um chip de categoria."));
        return;
    }
    beginWithAutoSwitch(QStringLiteral("sfx"), QStringLiteral("sfx"), QStringLiteral("moss-sfx-v2"), params);
}

void StudioController::generateVoiceDesign(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("text")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Texto da fala vazio"), QStringLiteral("Digite o texto que deseja sintetizar."));
        return;
    }
    beginWithAutoSwitch(QStringLiteral("voice_design"), QStringLiteral("voz"), QStringLiteral("qwen3-tts"), params);
}

void StudioController::generateVoiceClone(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("text")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Texto da fala vazio"), QStringLiteral("Digite a fala do personagem para gerar."));
        return;
    }
    const QString vid = params.value(QStringLiteral("voiceId")).toString().trimmed();
    const QString refPath = params.value(QStringLiteral("refAudioPath")).toString().trimmed();
    if (vid.isEmpty() && refPath.isEmpty()) {
        finishJob(false, QStringLiteral("Voz de referência ausente"),
                  QStringLiteral("Selecione um personagem salvo ou importe um áudio de referência (.wav/.mp3)."));
        return;
    }
    beginWithAutoSwitch(QStringLiteral("voice_clone"), QStringLiteral("voz"), QStringLiteral("qwen3-tts"), params);
}

void StudioController::refreshVoices()
{
    m_voicesLoading = true;
    emit voicesChanged();
    QNetworkRequest req((QUrl(voiceEndpoint() + QStringLiteral("/v1/voices"))));
    req.setTransferTimeout(6000);
    auto* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_voicesLoading = false;
            emit voicesChanged();
            return;
        }
        applyVoicesListJson(reply->readAll());
    });
}

void StudioController::saveVoiceCharacter(const QVariantMap& params)
{
    const QString name = params.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty()) {
        emit voiceSaved(false, QStringLiteral("Informe um nome para o personagem."), QString());
        return;
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("name"), name);
    payload.insert(QStringLiteral("ref_text"), params.value(QStringLiteral("refText")).toString().trimmed());
    payload.insert(QStringLiteral("instruct"), params.value(QStringLiteral("instruct")).toString().trimmed());
    const QString defLang = m_settings ? m_settings->voiceDefaultLanguage() : QStringLiteral("Portuguese");
    payload.insert(QStringLiteral("language"), params.value(QStringLiteral("language"), defLang).toString().trimmed());
    payload.insert(QStringLiteral("notes"), params.value(QStringLiteral("notes")).toString().trimmed());

    const QString remotePath = params.value(QStringLiteral("sourceAudioRemotePath")).toString().trimmed();
    const QString localPathRaw = params.value(QStringLiteral("sourceAudioPath")).toString().trimmed();
    const QString localPath = localPathRaw.startsWith(QStringLiteral("file://"))
        ? QUrl(localPathRaw).toLocalFile()
        : localPathRaw;

    if (!remotePath.isEmpty() && (!m_settings || m_settings->isLocalHostConnection() || localPath.isEmpty())) {
        payload.insert(QStringLiteral("source_audio_path"), remotePath);
    } else if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
        QFile f(localPath);
        if (f.open(QIODevice::ReadOnly)) {
            payload.insert(QStringLiteral("audio_b64"), QString::fromLatin1(f.readAll().toBase64()));
            payload.insert(QStringLiteral("filename"), QFileInfo(localPath).fileName());
        } else {
            payload.insert(QStringLiteral("source_audio_path"), localPath);
        }
    } else if (!remotePath.isEmpty()) {
        payload.insert(QStringLiteral("source_audio_path"), remotePath);
    } else {
        emit voiceSaved(false, QStringLiteral("Nenhum áudio de referência disponível para salvar."), QString());
        return;
    }

    QNetworkRequest req((QUrl(voiceEndpoint() + QStringLiteral("/v1/voices"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(20000);
    auto* reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || !obj.value(QStringLiteral("ok")).toBool(false)) {
            const QString err = obj.value(QStringLiteral("detail")).toString(reply->errorString());
            emit voiceSaved(false, err.isEmpty() ? QStringLiteral("Falha ao salvar personagem.") : err, QString());
            return;
        }
        const auto voiceObj = obj.value(QStringLiteral("voice")).toObject();
        const QString vid = voiceObj.value(QStringLiteral("id")).toString();
        const QString vname = voiceObj.value(QStringLiteral("name")).toString();
        refreshVoices();
        emit voiceSaved(true, QStringLiteral("Personagem \"%1\" salvo na biblioteca!").arg(vname), vid);
    });
}

void StudioController::deleteVoiceCharacter(const QString& voiceId)
{
    const QString clean = voiceId.trimmed();
    if (clean.isEmpty()) return;
    QNetworkRequest req((QUrl(voiceEndpoint() + QStringLiteral("/v1/voices/") + clean)));
    req.setTransferTimeout(10000);
    auto* reply = m_nam.deleteResource(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        refreshVoices();
    });
}

void StudioController::testVoiceConnection()
{
    m_voiceHealthOk = false;
    m_voiceHealthStatus = QStringLiteral("Testando %1/health...").arg(voiceEndpoint());
    emit voiceHealthChanged();

    QNetworkRequest req((QUrl(voiceEndpoint() + QStringLiteral("/health"))));
    req.setTransferTimeout(5000);
    auto* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || !obj.value(QStringLiteral("ok")).toBool(false)) {
            m_voiceHealthOk = false;
            m_voiceHealthStatus = QStringLiteral("Offline (%1): %2").arg(voiceEndpoint(), reply->errorString());
            emit voiceHealthChanged();
            return;
        }
        const QString loadedModel = obj.value(QStringLiteral("loaded_model")).toString(QStringLiteral("none"));
        const QString attn = obj.value(QStringLiteral("attn_implementation")).toString(QStringLiteral("sdpa"));
        const int vramUsed = obj.value(QStringLiteral("vram_used_mib")).toInt(0);
        const int voicesCount = obj.value(QStringLiteral("voices_count")).toInt(0);
        m_voiceHealthOk = true;
        m_voiceHealthStatus = QStringLiteral("Online · Qwen3-TTS (%1 · modelo: %2 · %3 vozes · %4 MiB VRAM)")
            .arg(attn, loadedModel)
            .arg(voicesCount)
            .arg(vramUsed);
        emit voiceHealthChanged();
        refreshVoices();
    });
}

void StudioController::dispatchImageJob(const QVariantMap& params)
{
    const QJsonObject payload = buildImagePayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("image")) : QStringLiteral("http://127.0.0.1:8081");
    m_activeOutputExt = payload.value(QStringLiteral("output_format")).toString(QStringLiteral("png"));
    if (m_activeOutputExt == QStringLiteral("jpeg")) m_activeOutputExt = QStringLiteral("jpg");
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1×%2 · %3 steps")
        .arg(payload.value(QStringLiteral("width")).toInt())
        .arg(payload.value(QStringLiteral("height")).toInt())
        .arg(payload.value(QStringLiteral("sample_params")).toObject().value(QStringLiteral("sample_steps")).toInt());
    m_jobStatusText = QStringLiteral("Enviando tarefa para sd-server...");
    emit jobChanged();

    m_timeoutTimer.start(240000);
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/img_gen"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(25000);
    m_activeReply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data()]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || !obj.contains(QStringLiteral("id"))) {
            const QString err = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message"))
                                    .toString(obj.value(QStringLiteral("detail")).toString(reply->errorString()));
            finishJob(false, QStringLiteral("Falha ao enviar (HTTP %1)").arg(httpCode), err.isEmpty() ? QString::fromUtf8(raw.left(300)) : err);
            return;
        }
        m_activeJobId = obj.value(QStringLiteral("id")).toString();
        m_jobStatusText = QStringLiteral("Na fila (%1)...").arg(m_activeJobId);
        emit jobChanged();
        m_pollTimer.start();
    });
}

void StudioController::dispatchVideoJob(const QVariantMap& params)
{
    const QJsonObject payload = buildVideoPayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("video")) : QStringLiteral("http://127.0.0.1:8081");
    m_activeOutputExt = payload.value(QStringLiteral("output_format")).toString(QStringLiteral("mp4"));
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1×%2 · %3f @ %4fps")
        .arg(payload.value(QStringLiteral("width")).toInt())
        .arg(payload.value(QStringLiteral("height")).toInt())
        .arg(payload.value(QStringLiteral("video_frames")).toInt())
        .arg(payload.value(QStringLiteral("fps")).toInt());
    m_jobStatusText = QStringLiteral("Enviando tarefa de vídeo (Wan 2.2)...");
    emit jobChanged();

    m_timeoutTimer.start(600000);
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/vid_gen"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(25000);
    m_activeReply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data()]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || !obj.contains(QStringLiteral("id"))) {
            const QString err = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message"))
                                    .toString(obj.value(QStringLiteral("detail")).toString(reply->errorString()));
            finishJob(false, QStringLiteral("Falha ao enviar vídeo (HTTP %1)").arg(httpCode), err.isEmpty() ? QString::fromUtf8(raw.left(300)) : err);
            return;
        }
        m_activeJobId = obj.value(QStringLiteral("id")).toString();
        m_jobStatusText = QStringLiteral("Na fila (%1)...").arg(m_activeJobId);
        emit jobChanged();
        m_pollTimer.start();
    });
}

void StudioController::dispatchMusicJob(const QVariantMap& params)
{
    const QJsonObject payload = buildMusicPayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("music")) : QStringLiteral("http://127.0.0.1:8001");
    m_activeOutputExt = payload.value(QStringLiteral("audio_format")).toString(QStringLiteral("wav"));
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1s · %2 · XL 4B")
        .arg(qRound(payload.value(QStringLiteral("audio_duration")).toDouble()))
        .arg(m_activeOutputExt.toUpper());
    m_jobStatusText = QStringLiteral("Enviando faixa instrumental para ACE-Step XL...");
    emit jobChanged();

    m_timeoutTimer.start(480000);
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/release_task"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(25000);
    m_activeReply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data()]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        const QString taskId = obj.value(QStringLiteral("data")).toObject().value(QStringLiteral("task_id")).toString();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || taskId.isEmpty()) {
            const QString err = obj.value(QStringLiteral("error")).toString(obj.value(QStringLiteral("detail")).toString(reply->errorString()));
            finishJob(false, QStringLiteral("Falha ao enviar faixa (HTTP %1)").arg(httpCode), err);
            return;
        }
        m_activeJobId = taskId;
        m_jobStatusText = QStringLiteral("Compondo faixa instrumental (XL 4B)...");
        emit jobChanged();
        m_pollTimer.start();
    });
}

void StudioController::dispatchSfxJob(const QVariantMap& params)
{
    const QJsonObject payload = buildSfxPayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("sfx")) : QStringLiteral("http://127.0.0.1:8002");
    m_activeOutputExt = QStringLiteral("wav");
    const int batch = payload.value(QStringLiteral("batch_size")).toInt(1);
    const int steps = payload.value(QStringLiteral("num_inference_steps")).toInt(50);
    const double secs = payload.value(QStringLiteral("seconds")).toDouble(3.0);
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1s · %2 steps · 48kHz/24b")
        .arg(QString::number(secs, 'f', 1))
        .arg(steps);
    m_jobProgress = 0.15;
    m_jobStatusText = batch > 1
        ? QStringLiteral("Gerando %1 variações de SFX (MOSS v2.0)...").arg(batch)
        : QStringLiteral("Gerando efeito sonoro 48 kHz (MOSS v2.0)...");
    emit jobChanged();

    m_timeoutTimer.start(360000);
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/v1/sfx/generate"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(350000);
    m_activeReply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data(), steps]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto obj = QJsonDocument::fromJson(raw).object();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || !obj.value(QStringLiteral("ok")).toBool(false)) {
            const QString err = obj.value(QStringLiteral("detail")).toString(
                obj.value(QStringLiteral("error")).toString(reply->errorString()));
            finishJob(false, QStringLiteral("Falha ao gerar SFX (HTTP %1)").arg(httpCode),
                      err.isEmpty() ? QString::fromUtf8(raw.left(300)) : err);
            return;
        }

        const auto filesArr = obj.value(QStringLiteral("files")).toArray();
        if (filesArr.isEmpty()) {
            finishJob(false, QStringLiteral("Nenhum SFX retornado"), QStringLiteral("Servidor devolveu lista vazia."));
            return;
        }

        const QString seedStr = QString::number(obj.value(QStringLiteral("seed")).toInteger(-1));
        const double firstDur = filesArr.first().toObject().value(QStringLiteral("duration_s")).toDouble(0.0);
        const QString metaStr = filesArr.size() > 1
            ? QStringLiteral("%1 variações · %2 steps · 48kHz/24b").arg(filesArr.size()).arg(steps)
            : QStringLiteral("%1s · %2 steps · 48kHz/24b").arg(QString::number(firstDur, 'f', 2)).arg(steps);

        QVariantList localItems;
        QVariantList remoteQueue;
        for (int i = 0; i < filesArr.size(); ++i) {
            const auto fo = filesArr.at(i).toObject();
            const QString serverPath = fo.value(QStringLiteral("path")).toString();
            const QString fileName = fo.value(QStringLiteral("filename")).toString();
            const QString relUrl = fo.value(QStringLiteral("url")).toString();
            QVariantMap item;
            item.insert(QStringLiteral("path"), serverPath);
            item.insert(QStringLiteral("filename"), fileName.isEmpty() ? QFileInfo(serverPath).fileName() : fileName);
            item.insert(QStringLiteral("durationS"), fo.value(QStringLiteral("duration_s")).toDouble(0.0));
            item.insert(QStringLiteral("seed"), static_cast<qint64>(fo.value(QStringLiteral("seed")).toInteger(-1)));
            item.insert(QStringLiteral("index"), fo.value(QStringLiteral("index")).toInt(i + 1));
            item.insert(QStringLiteral("trimmed"), fo.value(QStringLiteral("trimmed")).toBool(false));
            item.insert(QStringLiteral("remoteUrl"), relUrl);

            if (!serverPath.isEmpty() && QFileInfo::exists(serverPath)) {
                item.insert(QStringLiteral("url"), QUrl::fromLocalFile(serverPath).toString());
                localItems.append(item);
            } else if (!relUrl.isEmpty()) {
                remoteQueue.append(item);
            }
        }

        if (remoteQueue.isEmpty()) {
            if (localItems.isEmpty()) {
                finishJob(false, QStringLiteral("Erro ao localizar WAV"), QStringLiteral("Arquivo gerado não encontrado."));
                return;
            }
            finalizeSfxBatch(localItems, seedStr, metaStr);
            return;
        }

        // Remote client (e.g. Mac mini M4): stream each generated WAV from /v1/audio to local outputDir
        m_completedSfxBatch = localItems;
        m_pendingSfxDownloads = remoteQueue;
        m_pendingSfxSeed = seedStr;
        m_pendingSfxMeta = metaStr;
        m_jobProgress = 0.85;
        m_jobStatusText = QStringLiteral("Baixando SFX do servidor (%1)...").arg(remoteQueue.size());
        emit jobChanged();
        downloadNextSfxRemote();
    });
}

void StudioController::downloadNextSfxRemote()
{
    if (!m_busy) return;
    if (m_pendingSfxDownloads.isEmpty()) {
        if (m_completedSfxBatch.isEmpty()) {
            finishJob(false, QStringLiteral("Falha no download de SFX"), QStringLiteral("Nenhum arquivo baixado."));
            return;
        }
        finalizeSfxBatch(m_completedSfxBatch, m_pendingSfxSeed, m_pendingSfxMeta);
        return;
    }

    QVariantMap item = m_pendingSfxDownloads.takeFirst().toMap();
    const QString relUrl = item.value(QStringLiteral("remoteUrl")).toString();
    const QString fullUrl = relUrl.startsWith(QStringLiteral("http")) ? relUrl : (m_activeEndpoint + relUrl);

    QNetworkRequest req((QUrl(fullUrl)));
    req.setTransferTimeout(60000);
    m_activeReply = m_nam.get(req);
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data(), item]() mutable {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        if (reply->error() != QNetworkReply::NoError) {
            finishJob(false, QStringLiteral("Falha no download de SFX"), reply->errorString());
            return;
        }
        const QByteArray bytes = reply->readAll();
        if (bytes.isEmpty()) {
            finishJob(false, QStringLiteral("WAV vazio"), QStringLiteral("Servidor devolveu 0 bytes."));
            return;
        }
        const QString dir = outputDirFor(QStringLiteral("sfx"));
        QString fname = item.value(QStringLiteral("filename")).toString().trimmed();
        if (fname.isEmpty()) {
            fname = QStringLiteral("sfx_%1.wav").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
        }
        const QString outPath = dir + QLatin1Char('/') + fname;
        QFile f(outPath);
        if (!f.open(QIODevice::WriteOnly)) {
            finishJob(false, QStringLiteral("Erro ao salvar WAV"), outPath);
            return;
        }
        f.write(bytes);
        f.close();
        item.insert(QStringLiteral("path"), outPath);
        item.insert(QStringLiteral("url"), QUrl::fromLocalFile(outPath).toString());
        m_completedSfxBatch.append(item);
        downloadNextSfxRemote();
    });
}

void StudioController::finalizeSfxBatch(const QVariantList& items, const QString& seedStr, const QString& metaSummary)
{
    m_lastSfxBatch = items;
    const QString firstPath = items.first().toMap().value(QStringLiteral("path")).toString();
    m_lastSfxPath = firstPath;
    if (!seedStr.isEmpty()) m_lastSeedUsed = seedStr;
    m_lastMetaText = metaSummary;
    m_pendingSfxDownloads.clear();
    m_completedSfxBatch.clear();
    refreshHistory();
    emit outputReady(QStringLiteral("sfx"), firstPath);
    finishJob(true, items.size() > 1
        ? QStringLiteral("%1 variações de SFX concluídas!").arg(items.size())
        : QStringLiteral("Efeito sonoro concluído!"));
}

void StudioController::dispatchVoiceDesignJob(const QVariantMap& params)
{
    const QJsonObject payload = buildVoiceDesignPayload(params);
    m_activeEndpoint = voiceEndpoint();
    m_activeOutputExt = QStringLiteral("wav");
    const int sr = payload.value(QStringLiteral("sample_rate")).toInt(48000);
    const QString lang = payload.value(QStringLiteral("language")).toString(QStringLiteral("Portuguese"));
    const QString spokenText = payload.value(QStringLiteral("text")).toString();
    const QString instruct = payload.value(QStringLiteral("instruct")).toString();
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("VoiceDesign · %1 · %2 kHz").arg(lang).arg(sr / 1000);
    m_jobProgress = 0.2;
    m_jobStatusText = QStringLiteral("Criando voz inédita (Qwen3-TTS VoiceDesign)...");
    emit jobChanged();

    m_timeoutTimer.start(300000);
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/v1/voice/design"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(290000);
    m_activeReply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data(), spokenText, instruct, lang]() {
        handleVoiceGenerationReply(reply, QStringLiteral("VoiceDesign"), spokenText, instruct, lang);
    });
}

void StudioController::dispatchVoiceCloneJob(const QVariantMap& params)
{
    const QJsonObject payload = buildVoiceClonePayload(params);
    m_activeEndpoint = voiceEndpoint();
    m_activeOutputExt = QStringLiteral("wav");
    const int sr = payload.value(QStringLiteral("sample_rate")).toInt(48000);
    const QString lang = payload.value(QStringLiteral("language")).toString(QStringLiteral("Portuguese"));
    const QString spokenText = payload.value(QStringLiteral("text")).toString();
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("Clonar Voz · %1 · %2 kHz").arg(lang).arg(sr / 1000);
    m_jobProgress = 0.2;
    m_jobStatusText = QStringLiteral("Clonando voz do personagem (Qwen3-TTS Base)...");
    emit jobChanged();

    m_timeoutTimer.start(300000);
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/v1/voice/clone"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(290000);
    m_activeReply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data(), spokenText, lang]() {
        handleVoiceGenerationReply(reply, QStringLiteral("Base Clone"), spokenText, QString(), lang);
    });
}

void StudioController::handleVoiceGenerationReply(QNetworkReply* reply, const QString& modeLabel,
                                                  const QString& spokenText, const QString& instruct,
                                                  const QString& language)
{
    if (!reply) return;
    reply->deleteLater();
    if (!m_busy) return;
    const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray raw = reply->readAll();
    const auto obj = QJsonDocument::fromJson(raw).object();
    if (reply->error() != QNetworkReply::NoError || httpCode >= 400 || !obj.value(QStringLiteral("ok")).toBool(false)) {
        const QString err = obj.value(QStringLiteral("detail")).toString(
            obj.value(QStringLiteral("error")).toString(reply->errorString()));
        finishJob(false, QStringLiteral("Falha ao gerar voz (HTTP %1)").arg(httpCode),
                  err.isEmpty() ? QString::fromUtf8(raw.left(300)) : err);
        return;
    }

    const auto fo = obj.value(QStringLiteral("file")).toObject();
    const QString serverPath = fo.value(QStringLiteral("path")).toString();
    const QString fileName = fo.value(QStringLiteral("filename")).toString();
    const QString relUrl = fo.value(QStringLiteral("url")).toString();
    const double durS = fo.value(QStringLiteral("duration_s")).toDouble(obj.value(QStringLiteral("duration_s")).toDouble(0.0));
    const double rtf = obj.value(QStringLiteral("rtf")).toDouble(0.0);
    const int sr = fo.value(QStringLiteral("sample_rate")).toInt(obj.value(QStringLiteral("sample_rate")).toInt(24000));
    const QString seedStr = QString::number(obj.value(QStringLiteral("seed")).toInteger(-1));
    const bool cached = obj.value(QStringLiteral("prompt_cached")).toBool(false);

    QString metaStr = QStringLiteral("%1 · %2s · RTF %3 · %4kHz")
        .arg(modeLabel)
        .arg(QString::number(durS, 'f', 1))
        .arg(QString::number(rtf, 'f', 2))
        .arg(sr / 1000);
    if (cached) metaStr += QStringLiteral(" · cache");

    m_lastVoiceRemotePath = serverPath;
    m_lastVoiceText = spokenText;
    if (!instruct.isEmpty()) m_lastVoiceInstruct = instruct;
    m_lastVoiceLanguage = language;

    if (!serverPath.isEmpty() && QFileInfo::exists(serverPath)) {
        finalizeVoiceOutput(serverPath, serverPath, seedStr, metaStr, modeLabel);
        return;
    }
    if (!relUrl.isEmpty()) {
        downloadVoiceRemote(relUrl, fileName, seedStr, metaStr, modeLabel);
        return;
    }
    finishJob(false, QStringLiteral("Áudio de voz não localizado"), QStringLiteral("Servidor não retornou caminho ou URL do WAV."));
}

void StudioController::downloadVoiceRemote(const QString& relOrAbsUrl, const QString& filename,
                                           const QString& seedStr, const QString& metaSummary,
                                           const QString& modeLabel)
{
    const QString fullUrl = relOrAbsUrl.startsWith(QStringLiteral("http"))
        ? relOrAbsUrl
        : (m_activeEndpoint + relOrAbsUrl);
    m_jobProgress = 0.85;
    m_jobStatusText = QStringLiteral("Baixando áudio de voz do servidor...");
    emit jobChanged();

    QNetworkRequest req((QUrl(fullUrl)));
    req.setTransferTimeout(60000);
    m_activeReply = m_nam.get(req);
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data(), filename, seedStr, metaSummary, modeLabel]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        if (reply->error() != QNetworkReply::NoError) {
            finishJob(false, QStringLiteral("Falha no download de voz"), reply->errorString());
            return;
        }
        const QByteArray bytes = reply->readAll();
        if (bytes.isEmpty()) {
            finishJob(false, QStringLiteral("WAV de voz vazio"), QStringLiteral("Servidor devolveu 0 bytes."));
            return;
        }
        const QString dir = outputDirFor(QStringLiteral("voz"));
        QString fname = filename.trimmed();
        if (fname.isEmpty()) {
            fname = QStringLiteral("voz_%1.wav").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
        }
        const QString outPath = dir + QLatin1Char('/') + fname;
        QFile f(outPath);
        if (!f.open(QIODevice::WriteOnly)) {
            finishJob(false, QStringLiteral("Erro ao salvar WAV de voz"), outPath);
            return;
        }
        f.write(bytes);
        f.close();
        finalizeVoiceOutput(outPath, m_lastVoiceRemotePath, seedStr, metaSummary, modeLabel);
    });
}

void StudioController::finalizeVoiceOutput(const QString& localPath, const QString& remotePath,
                                           const QString& seedStr, const QString& metaSummary,
                                           const QString& modeLabel)
{
    m_lastVoicePath = localPath;
    if (!remotePath.isEmpty()) m_lastVoiceRemotePath = remotePath;
    if (!seedStr.isEmpty()) m_lastSeedUsed = seedStr;
    m_lastMetaText = metaSummary;
    refreshHistory();
    emit outputReady(QStringLiteral("voz"), localPath);
    finishJob(true, QStringLiteral("Voz (%1) concluída!").arg(modeLabel));
}

void StudioController::pollSdJob()
{
    if (m_activeJobId.isEmpty()) return;
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/jobs/") + m_activeJobId)));
    req.setTransferTimeout(10000);
    m_activeReply = m_nam.get(req);
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data()]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400) {
            if (++m_pollFailures >= 3 || httpCode == 404 || httpCode == 410 || httpCode >= 500) {
                finishJob(false, QStringLiteral("Erro ao consultar tarefa (HTTP %1)").arg(httpCode), reply->errorString());
            }
            return;
        }
        m_pollFailures = 0;
        QJsonParseError perr;
        const auto doc = QJsonDocument::fromJson(reply->readAll(), &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (++m_pollFailures >= 3) {
                finishJob(false, QStringLiteral("Resposta inválida do sd-server"), perr.errorString());
            }
            return;
        }
        const auto o = doc.object();
        const QString st = o.value(QStringLiteral("status")).toString();
        const auto prog = o.value(QStringLiteral("progress")).toObject();
        const QString stage = prog.value(QStringLiteral("stage")).toString();
        const double done = prog.value(QStringLiteral("completed")).toDouble(0.0);
        const double total = prog.value(QStringLiteral("total")).toDouble(0.0);
        if (total > 0.0) {
            m_jobProgress = qBound(0.0, done / total, 1.0);
            m_jobStatusText = QStringLiteral("%1 (%2/%3)").arg(stage).arg(static_cast<int>(done)).arg(static_cast<int>(total));
        } else if (!stage.isEmpty()) {
            m_jobStatusText = QStringLiteral("Estágio: %1").arg(stage);
        }
        emit jobChanged();

        if (st == QStringLiteral("completed")) {
            const auto res = o.value(QStringLiteral("result")).toObject();
            if (m_activeJobKind == QStringLiteral("video")) {
                const QString b64 = res.value(QStringLiteral("b64_json")).toString();
                const QString fmt = res.value(QStringLiteral("output_format")).toString(m_activeOutputExt);
                const QString saved = saveBase64File(QStringLiteral("video"), QStringLiteral("wan22"), fmt, b64);
                if (saved.isEmpty()) {
                    finishJob(false, QStringLiteral("Erro ao salvar vídeo"), QStringLiteral("Resposta vazia ou inválida."));
                    return;
                }
                m_lastVideoPath = saved;
                m_lastMetaText = QStringLiteral("%1f @ %2fps · %3")
                    .arg(res.value(QStringLiteral("frame_count")).toInt())
                    .arg(res.value(QStringLiteral("fps")).toInt())
                    .arg(fmt.toUpper());
                refreshHistory();
                emit outputReady(QStringLiteral("video"), saved);
                finishJob(true, QStringLiteral("Vídeo concluído!"));
            } else {
                const auto imgs = res.value(QStringLiteral("images")).toArray();
                const QString fmt = res.value(QStringLiteral("output_format")).toString(m_activeOutputExt);
                const QString ext = (fmt == QStringLiteral("jpeg")) ? QStringLiteral("jpg") : fmt;
                QString lastSaved;
                for (int i = 0; i < imgs.size(); ++i) {
                    const QString b64 = imgs.at(i).toObject().value(QStringLiteral("b64_json")).toString();
                    const QString saved = saveBase64File(QStringLiteral("image"), QStringLiteral("img"), ext, b64);
                    if (!saved.isEmpty()) lastSaved = saved;
                }
                if (lastSaved.isEmpty()) {
                    finishJob(false, QStringLiteral("Erro ao salvar imagem"), QStringLiteral("Nenhuma imagem retornada."));
                    return;
                }
                m_lastImagePath = lastSaved;
                refreshHistory();
                emit outputReady(QStringLiteral("image"), lastSaved);
                finishJob(true, imgs.size() > 1 ? QStringLiteral("%1 imagens geradas!").arg(imgs.size()) : QStringLiteral("Imagem concluída!"));
            }
        } else if (st == QStringLiteral("failed") || st == QStringLiteral("cancelled")) {
            const QString msg = o.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(st);
            finishJob(false, st == QStringLiteral("cancelled") ? QStringLiteral("Cancelado") : QStringLiteral("Falhou"), msg);
        }
    });
}

void StudioController::pollMusicJob()
{
    if (m_activeJobId.isEmpty()) return;
    QJsonObject body;
    body.insert(QStringLiteral("task_id_list"), QJsonArray{m_activeJobId});
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/query_result"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(10000);
    m_activeReply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data()]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || httpCode >= 400) {
            if (++m_pollFailures >= 3 || httpCode >= 500) {
                finishJob(false, QStringLiteral("Erro ao consultar ACE-Step (HTTP %1)").arg(httpCode), reply->errorString());
            }
            return;
        }
        m_pollFailures = 0;
        const auto root = QJsonDocument::fromJson(reply->readAll()).object();
        const auto arr = root.value(QStringLiteral("data")).toArray();
        if (arr.isEmpty()) return;
        const auto entry = arr.first().toObject();
        const int st = entry.value(QStringLiteral("status")).toInt(0);
        if (st == 0) {
            m_jobProgress = qMin(0.92, m_jobProgress + 0.04);
            m_jobStatusText = QStringLiteral("Gerando trilha instrumental (XL 4B)...");
            emit jobChanged();
            return;
        }
        if (st == 2) {
            finishJob(false, QStringLiteral("Falha na geração"), entry.value(QStringLiteral("error")).toString(QStringLiteral("ACE-Step retornou erro.")));
            return;
        }
        const QJsonArray resArr = QJsonDocument::fromJson(entry.value(QStringLiteral("result")).toString().toUtf8()).array();
        if (resArr.isEmpty()) {
            finishJob(false, QStringLiteral("Falha ao ler faixa"), QStringLiteral("Resultado vazio."));
            return;
        }
        const auto item = resArr.first().toObject();
        const QString fileUrl = item.value(QStringLiteral("file")).toString();
        const QString seedVal = item.value(QStringLiteral("seed_value")).toString();
        const auto metas = item.value(QStringLiteral("metas")).toObject();
        const QString metaStr = QStringLiteral("%1 BPM · %2 · %3s · XL 4B")
            .arg(metas.value(QStringLiteral("bpm")).toInt())
            .arg(metas.value(QStringLiteral("keyscale")).toString())
            .arg(metas.value(QStringLiteral("duration")).toInt());
        m_pollTimer.stop();
        downloadMusicAudio(fileUrl, m_activeOutputExt, metaStr, seedVal);
    });
}

void StudioController::downloadMusicAudio(const QString& relOrAbsUrl, const QString& format, const QString& metaSummary, const QString& seedStr)
{
    const QString fullUrl = relOrAbsUrl.startsWith(QStringLiteral("http"))
        ? relOrAbsUrl
        : (m_activeEndpoint + relOrAbsUrl);
    m_jobStatusText = QStringLiteral("Baixando áudio gerado...");
    emit jobChanged();

    QNetworkRequest req((QUrl(fullUrl)));
    req.setTransferTimeout(60000);
    m_activeReply = m_nam.get(req);
    connect(m_activeReply, &QNetworkReply::finished, this, [this, reply = m_activeReply.data(), format, metaSummary, seedStr]() {
        if (!reply) return;
        reply->deleteLater();
        if (!m_busy) return;
        if (reply->error() != QNetworkReply::NoError) {
            finishJob(false, QStringLiteral("Falha no download"), reply->errorString());
            return;
        }
        const QByteArray bytes = reply->readAll();
        if (bytes.isEmpty()) {
            finishJob(false, QStringLiteral("Áudio vazio"), QStringLiteral("Servidor devolveu 0 bytes."));
            return;
        }
        const QString dir = outputDirFor(QStringLiteral("music"));
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        const QString outPath = QStringLiteral("%1/acestep_xl_%2.%3").arg(dir, stamp, format.isEmpty() ? QStringLiteral("wav") : format);
        QFile f(outPath);
        if (!f.open(QIODevice::WriteOnly)) {
            finishJob(false, QStringLiteral("Erro ao salvar"), outPath);
            return;
        }
        f.write(bytes);
        f.close();

        m_lastMusicPath = outPath;
        if (!seedStr.isEmpty()) m_lastSeedUsed = seedStr;
        m_lastMetaText = metaSummary;
        refreshHistory();
        emit outputReady(QStringLiteral("music"), outPath);
        finishJob(true, QStringLiteral("Música concluída!"));
    });
}

void StudioController::cancelActiveJob()
{
    if (!m_busy) return;
    m_pollTimer.stop();
    m_switchWaitTimer.stop();
    m_timeoutTimer.stop();
    m_waitingForSwitch = false;
    if (m_activeReply) {
        m_activeReply->abort();
        m_activeReply.clear();
    }
    if (!m_activeJobId.isEmpty()
        && m_activeJobKind != QStringLiteral("music")
        && m_activeJobKind != QStringLiteral("sfx")
        && m_activeJobKind != QStringLiteral("voice_design")
        && m_activeJobKind != QStringLiteral("voice_clone")) {
        QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/jobs/") + m_activeJobId + QStringLiteral("/cancel"))));
        m_nam.post(req, QByteArray());
    }
    m_pendingSfxDownloads.clear();
    m_completedSfxBatch.clear();
    finishJob(false, QStringLiteral("Cancelado pelo usuário"));
}

void StudioController::simulateJobErrorForTest(const QString& statusText, const QString& err)
{
    m_busy = true;
    finishJob(false, statusText, err);
}

void StudioController::finishJob(bool ok, const QString& statusText, const QString& err)
{
    m_pollTimer.stop();
    m_switchWaitTimer.stop();
    m_timeoutTimer.stop();
    m_elapsedTimerUi.stop();
    m_waitingForSwitch = false;
    m_busy = false;
    m_activeJobId.clear();
    m_activeReply.clear();
    m_elapsedMs = static_cast<int>(m_elapsed.isValid() ? m_elapsed.elapsed() : 0);
    m_jobProgress = ok ? 1.0 : 0.0;
    m_jobStatusText = statusText;
    m_lastError = err;
    emit jobChanged();
}

void StudioController::openExportsFolder(const QString& kind) const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(outputDirFor(kind)));
}

QString StudioController::exportMusicForDaVinci(const QString& srcPath)
{
    if (srcPath.isEmpty() || !QFileInfo::exists(srcPath)) return QString();
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    const QFileInfo fi(srcPath);
    const QString outPath = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral("_davinci_48k24b.wav");
    if (ffmpeg.isEmpty()) {
        return srcPath;
    }
    QProcess p;
    p.start(ffmpeg, {
        QStringLiteral("-y"), QStringLiteral("-i"), srcPath,
        QStringLiteral("-ar"), QStringLiteral("48000"),
        QStringLiteral("-ac"), QStringLiteral("2"),
        QStringLiteral("-c:a"), QStringLiteral("pcm_s24le"),
        outPath
    });
    if (p.waitForFinished(30000) && p.exitCode() == 0 && QFileInfo::exists(outPath)) {
        refreshHistory();
        return outPath;
    }
    return srcPath;
}

QString StudioController::defaultPrefsJson() const
{
    QJsonObject o;
    QJsonObject img;
    img.insert(QStringLiteral("mode"), QStringLiteral("generate"));
    img.insert(QStringLiteral("profile"), QStringLiteral("z-image-turbo"));
    img.insert(QStringLiteral("qualityPreset"), QStringLiteral("balanced"));
    img.insert(QStringLiteral("width"), 1280);
    img.insert(QStringLiteral("height"), 720);
    img.insert(QStringLiteral("steps"), 9);
    img.insert(QStringLiteral("cfgScale"), 1.0);
    img.insert(QStringLiteral("sampler"), QStringLiteral("euler"));
    img.insert(QStringLiteral("scheduler"), QStringLiteral("discrete"));
    img.insert(QStringLiteral("batchCount"), 1);
    img.insert(QStringLiteral("strength"), 0.75);
    img.insert(QStringLiteral("seed"), -1);
    img.insert(QStringLiteral("outputFormat"), QStringLiteral("png"));
    img.insert(QStringLiteral("vaeTiling"), true);
    img.insert(QStringLiteral("negativePrompt"), QString());

    QJsonObject vid;
    vid.insert(QStringLiteral("mode"), QStringLiteral("t2v"));
    vid.insert(QStringLiteral("qualityPreset"), QStringLiteral("balanced"));
    vid.insert(QStringLiteral("width"), 832);
    vid.insert(QStringLiteral("height"), 480);
    vid.insert(QStringLiteral("frames"), 33);
    vid.insert(QStringLiteral("fps"), 16);
    vid.insert(QStringLiteral("steps"), 16);
    vid.insert(QStringLiteral("cfgScale"), 5.0);
    vid.insert(QStringLiteral("flowShift"), 5.0);
    vid.insert(QStringLiteral("sampler"), QStringLiteral("euler"));
    vid.insert(QStringLiteral("scheduler"), QStringLiteral("discrete"));
    vid.insert(QStringLiteral("seed"), -1);
    vid.insert(QStringLiteral("outputFormat"), QStringLiteral("mp4"));
    vid.insert(QStringLiteral("negativePrompt"), QString());

    QJsonObject mus;
    mus.insert(QStringLiteral("duration"), 30);
    mus.insert(QStringLiteral("bpm"), 118);
    mus.insert(QStringLiteral("keyScale"), QStringLiteral("Auto"));
    mus.insert(QStringLiteral("batchSize"), 1);
    mus.insert(QStringLiteral("steps"), 8);
    mus.insert(QStringLiteral("guidanceScale"), 7.0);
    mus.insert(QStringLiteral("temperature"), 0.85);
    mus.insert(QStringLiteral("seed"), -1);
    mus.insert(QStringLiteral("audioFormat"), QStringLiteral("wav"));

    QJsonObject sfx;
    sfx.insert(QStringLiteral("qualityPreset"), QStringLiteral("balanced"));
    sfx.insert(QStringLiteral("seconds"), 3.0);
    sfx.insert(QStringLiteral("steps"), 50);
    sfx.insert(QStringLiteral("cfgScale"), 4.0);
    sfx.insert(QStringLiteral("sigmaShift"), 5.0);
    sfx.insert(QStringLiteral("batchSize"), 1);
    sfx.insert(QStringLiteral("trimSilence"), true);
    sfx.insert(QStringLiteral("seed"), -1);

    QJsonObject voice;
    voice.insert(QStringLiteral("mode"), QStringLiteral("design"));
    voice.insert(QStringLiteral("language"), m_settings ? m_settings->voiceDefaultLanguage() : QStringLiteral("Portuguese"));
    voice.insert(QStringLiteral("sampleRate"), m_settings ? m_settings->voiceDefaultSampleRate() : 48000);
    voice.insert(QStringLiteral("xVectorOnly"), false);
    voice.insert(QStringLiteral("seed"), -1);

    o.insert(QStringLiteral("image"), img);
    o.insert(QStringLiteral("video"), vid);
    o.insert(QStringLiteral("music"), mus);
    o.insert(QStringLiteral("sfx"), sfx);
    o.insert(QStringLiteral("voice"), voice);
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QString StudioController::prefsJson() const
{
    if (!m_settings || m_settings->studioPrefsJson().trimmed().isEmpty()) {
        return defaultPrefsJson();
    }
    return m_settings->studioPrefsJson();
}

void StudioController::savePrefsJson(const QString& json)
{
    if (!m_settings) return;
    m_settings->setStudioPrefsJson(json);
    emit prefsChanged();
}

} // namespace dfdx
