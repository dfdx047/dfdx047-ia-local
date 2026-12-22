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
#include <QNetworkReply>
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
        if (!m_busy) return;
        if (m_activeJobKind == QStringLiteral("music")) {
            pollMusicJob();
        } else {
            pollSdJob();
        }
    });

    m_elapsedTimerUi.setInterval(250);
    connect(&m_elapsedTimerUi, &QTimer::timeout, this, [this]() {
        if (m_busy) {
            m_elapsedMs = static_cast<int>(m_elapsed.elapsed());
            emit jobChanged();
        }
    });

    refreshHistory();
}

int StudioController::alignWanFrames(int requested)
{
    const int clamped = qMax(5, requested);
    const int rem = (clamped - 1) % 4;
    return rem == 0 ? clamped : (clamped + (4 - rem));
}

QString StudioController::exportsSubdir(const QString& name) const
{
    const QString base = m_settings ? m_settings->exportsDir() : QStringLiteral("/mnt/jogos/IA Local/exports");
    const QString path = base + QLatin1Char('/') + name;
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

QString StudioController::saveBase64File(const QString& subdir, const QString& prefix, const QString& ext, const QString& b64) const
{
    QByteArray rawB64 = b64.toUtf8();
    const int comma = rawB64.indexOf(',');
    if (comma >= 0 && rawB64.left(comma).contains("base64")) {
        rawB64 = rawB64.mid(comma + 1);
    }
    const QByteArray bytes = QByteArray::fromBase64(rawB64);
    if (bytes.isEmpty()) return QString();

    const QString dir = exportsSubdir(subdir);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString safeExt = ext.trimmed().isEmpty() ? QStringLiteral("bin") : ext.trimmed().toLower();
    const QString fullPath = QStringLiteral("%1/%2_%3.%4").arg(dir, prefix, stamp, safeExt);
    QFile f(fullPath);
    if (!f.open(QIODevice::WriteOnly)) return QString();
    f.write(bytes);
    f.close();
    return fullPath;
}

QVariantList StudioController::scanHistory(const QString& subdir, const QStringList& exts) const
{
    QDir dir(exportsSubdir(subdir));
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
    m_imageHistory = scanHistory(QStringLiteral("imagens"), {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp")});
    m_videoHistory = scanHistory(QStringLiteral("videos"), {QStringLiteral("mp4"), QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("webp")});
    m_musicHistory = scanHistory(QStringLiteral("musicas"), {QStringLiteral("wav"), QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("opus"), QStringLiteral("aac")});
    if (m_lastImagePath.isEmpty() && !m_imageHistory.isEmpty()) {
        m_lastImagePath = m_imageHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    if (m_lastVideoPath.isEmpty() && !m_videoHistory.isEmpty()) {
        m_lastVideoPath = m_videoHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    if (m_lastMusicPath.isEmpty() && !m_musicHistory.isEmpty()) {
        m_lastMusicPath = m_musicHistory.first().toMap().value(QStringLiteral("path")).toString();
    }
    emit resultsChanged();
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
            o.insert(QStringLiteral("init_image"), dataUrl);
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
    // Align dimensions to 32 (Wan 2.2 TI2V-5B requirement)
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
    const bool instrumental = p.value(QStringLiteral("instrumental"), true).toBool();
    const QString prompt = p.value(QStringLiteral("prompt")).toString().trimmed();
    const QString lyrics = instrumental ? QStringLiteral("[Instrumental]") : p.value(QStringLiteral("lyrics")).toString();
    o.insert(QStringLiteral("prompt"), prompt);
    o.insert(QStringLiteral("lyrics"), lyrics);
    o.insert(QStringLiteral("thinking"), p.value(QStringLiteral("thinking"), true).toBool());
    o.insert(QStringLiteral("vocal_language"), p.value(QStringLiteral("vocalLanguage"), QStringLiteral("en")).toString());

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

void StudioController::generateImage(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Prompt vazio"), QStringLiteral("Digite uma descrição para gerar ou editar a imagem."));
        return;
    }
    const QJsonObject payload = buildImagePayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("image")) : QStringLiteral("http://127.0.0.1:8081");
    m_activeJobKind = QStringLiteral("image");
    m_activeOutputExt = payload.value(QStringLiteral("output_format")).toString(QStringLiteral("png"));
    if (m_activeOutputExt == QStringLiteral("jpeg")) m_activeOutputExt = QStringLiteral("jpg");
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1×%2 · %3 steps").arg(payload.value(QStringLiteral("width")).toInt()).arg(payload.value(QStringLiteral("height")).toInt()).arg(payload.value(QStringLiteral("sample_params")).toObject().value(QStringLiteral("sample_steps")).toInt());
    m_busy = true;
    m_lastError.clear();
    m_jobProgress = 0.0;
    m_jobStatusText = QStringLiteral("Enviando tarefa para sd-server...");
    m_elapsed.restart();
    m_elapsedMs = 0;
    m_elapsedTimerUi.start();
    emit jobChanged();

    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/img_gen"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(20000);
    auto* reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || !obj.contains(QStringLiteral("id"))) {
            const QString err = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
            finishJob(false, QStringLiteral("Falha ao enviar"), err);
            return;
        }
        m_activeJobId = obj.value(QStringLiteral("id")).toString();
        m_jobStatusText = QStringLiteral("Na fila (id: %1)...").arg(m_activeJobId);
        emit jobChanged();
        m_pollTimer.start();
    });
}

void StudioController::generateVideo(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Prompt vazio"), QStringLiteral("Digite uma descrição para gerar o vídeo."));
        return;
    }
    const QJsonObject payload = buildVideoPayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("video")) : QStringLiteral("http://127.0.0.1:8081");
    m_activeJobKind = QStringLiteral("video");
    m_activeOutputExt = payload.value(QStringLiteral("output_format")).toString(QStringLiteral("mp4"));
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1×%2 · %3f @ %4fps")
        .arg(payload.value(QStringLiteral("width")).toInt())
        .arg(payload.value(QStringLiteral("height")).toInt())
        .arg(payload.value(QStringLiteral("video_frames")).toInt())
        .arg(payload.value(QStringLiteral("fps")).toInt());
    m_busy = true;
    m_lastError.clear();
    m_jobProgress = 0.0;
    m_jobStatusText = QStringLiteral("Enviando tarefa de vídeo (Wan 2.2)...");
    m_elapsed.restart();
    m_elapsedMs = 0;
    m_elapsedTimerUi.start();
    emit jobChanged();

    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/vid_gen"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(20000);
    auto* reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || !obj.contains(QStringLiteral("id"))) {
            const QString err = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
            finishJob(false, QStringLiteral("Falha ao enviar vídeo"), err);
            return;
        }
        m_activeJobId = obj.value(QStringLiteral("id")).toString();
        m_jobStatusText = QStringLiteral("Na fila (id: %1)...").arg(m_activeJobId);
        emit jobChanged();
        m_pollTimer.start();
    });
}

void StudioController::generateMusic(const QVariantMap& params)
{
    if (m_busy) return;
    if (params.value(QStringLiteral("prompt")).toString().trimmed().isEmpty()) {
        finishJob(false, QStringLiteral("Descrição vazia"), QStringLiteral("Descreva o estilo/clima musical ou selecione um chip."));
        return;
    }
    const QJsonObject payload = buildMusicPayload(params);
    m_activeEndpoint = m_hub ? m_hub->endpointForEngine(QStringLiteral("music")) : QStringLiteral("http://127.0.0.1:8001");
    m_activeJobKind = QStringLiteral("music");
    m_activeOutputExt = payload.value(QStringLiteral("audio_format")).toString(QStringLiteral("wav"));
    m_lastSeedUsed = QString::number(payload.value(QStringLiteral("seed")).toInteger(-1));
    m_lastMetaText = QStringLiteral("%1s · %2")
        .arg(qRound(payload.value(QStringLiteral("audio_duration")).toDouble()))
        .arg(m_activeOutputExt.toUpper());
    m_busy = true;
    m_lastError.clear();
    m_jobProgress = 0.0;
    m_jobStatusText = QStringLiteral("Enviando faixa para ACE-Step 1.5...");
    m_elapsed.restart();
    m_elapsedMs = 0;
    m_elapsedTimerUi.start();
    emit jobChanged();

    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/release_task"))));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(20000);
    auto* reply = m_nam.post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString taskId = obj.value(QStringLiteral("data")).toObject().value(QStringLiteral("task_id")).toString();
        if (reply->error() != QNetworkReply::NoError || taskId.isEmpty()) {
            finishJob(false, QStringLiteral("Falha ao enviar faixa"), obj.value(QStringLiteral("error")).toString(reply->errorString()));
            return;
        }
        m_activeJobId = taskId;
        m_jobStatusText = QStringLiteral("Compondo faixa...");
        emit jobChanged();
        m_pollTimer.start();
    });
}

void StudioController::pollSdJob()
{
    if (m_activeJobId.isEmpty()) return;
    QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/jobs/") + m_activeJobId)));
    req.setTransferTimeout(10000);
    auto* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return;
        const auto o = QJsonDocument::fromJson(reply->readAll()).object();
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
                const QString saved = saveBase64File(QStringLiteral("videos"), QStringLiteral("wan22"), fmt, b64);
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
                    const QString saved = saveBase64File(QStringLiteral("imagens"), QStringLiteral("img"), ext, b64);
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
    auto* reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return;
        const auto root = QJsonDocument::fromJson(reply->readAll()).object();
        const auto arr = root.value(QStringLiteral("data")).toArray();
        if (arr.isEmpty()) return;
        const auto entry = arr.first().toObject();
        const int st = entry.value(QStringLiteral("status")).toInt(0);
        if (st == 0) {
            m_jobProgress = qMin(0.92, m_jobProgress + 0.04);
            m_jobStatusText = QStringLiteral("Gerando áudio...");
            emit jobChanged();
            return;
        }
        if (st == 2) {
            finishJob(false, QStringLiteral("Falha na geração"), entry.value(QStringLiteral("error")).toString(QStringLiteral("ACE-Step retornou erro.")));
            return;
        }
        // Parse nested JSON string "result"
        const QJsonArray resArr = QJsonDocument::fromJson(entry.value(QStringLiteral("result")).toString().toUtf8()).array();
        if (resArr.isEmpty()) {
            finishJob(false, QStringLiteral("Falha ao ler faixa"), QStringLiteral("Resultado vazio."));
            return;
        }
        const auto item = resArr.first().toObject();
        const QString fileUrl = item.value(QStringLiteral("file")).toString();
        const QString seedVal = item.value(QStringLiteral("seed_value")).toString();
        const auto metas = item.value(QStringLiteral("metas")).toObject();
        const QString metaStr = QStringLiteral("%1 BPM · %2 · %3s")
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
    auto* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, format, metaSummary, seedStr]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            finishJob(false, QStringLiteral("Falha no download"), reply->errorString());
            return;
        }
        const QByteArray bytes = reply->readAll();
        if (bytes.isEmpty()) {
            finishJob(false, QStringLiteral("Áudio vazio"), QStringLiteral("Servidor devolveu 0 bytes."));
            return;
        }
        const QString dir = exportsSubdir(QStringLiteral("musicas"));
        const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        const QString outPath = QStringLiteral("%1/acestep_%2.%3").arg(dir, stamp, format.isEmpty() ? QStringLiteral("wav") : format);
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
    if (!m_activeJobId.isEmpty() && m_activeJobKind != QStringLiteral("music")) {
        QNetworkRequest req((QUrl(m_activeEndpoint + QStringLiteral("/sdcpp/v1/jobs/") + m_activeJobId + QStringLiteral("/cancel"))));
        m_nam.post(req, QByteArray());
    }
    finishJob(false, QStringLiteral("Cancelado pelo usuário"));
}

void StudioController::finishJob(bool ok, const QString& statusText, const QString& err)
{
    m_pollTimer.stop();
    m_elapsedTimerUi.stop();
    m_busy = false;
    m_activeJobId.clear();
    m_elapsedMs = static_cast<int>(m_elapsed.isValid() ? m_elapsed.elapsed() : 0);
    m_jobProgress = ok ? 1.0 : m_jobProgress;
    m_jobStatusText = statusText;
    m_lastError = err;
    emit jobChanged();
}

void StudioController::openExportsFolder(const QString& subdir) const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(exportsSubdir(subdir)));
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
    vid.insert(QStringLiteral("seed"), -1);
    vid.insert(QStringLiteral("outputFormat"), QStringLiteral("mp4"));
    vid.insert(QStringLiteral("negativePrompt"), QString());

    QJsonObject mus;
    mus.insert(QStringLiteral("instrumental"), true);
    mus.insert(QStringLiteral("profile"), QStringLiteral("acestep-turbo"));
    mus.insert(QStringLiteral("duration"), 30);
    mus.insert(QStringLiteral("bpm"), 118);
    mus.insert(QStringLiteral("keyScale"), QStringLiteral("Auto"));
    mus.insert(QStringLiteral("batchSize"), 1);
    mus.insert(QStringLiteral("steps"), 8);
    mus.insert(QStringLiteral("guidanceScale"), 7.0);
    mus.insert(QStringLiteral("temperature"), 0.85);
    mus.insert(QStringLiteral("seed"), -1);
    mus.insert(QStringLiteral("audioFormat"), QStringLiteral("wav"));

    o.insert(QStringLiteral("image"), img);
    o.insert(QStringLiteral("video"), vid);
    o.insert(QStringLiteral("music"), mus);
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
