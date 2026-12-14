#include "network/LlmClient.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkRequest>

namespace dfdx {

LlmClient::LlmClient(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
}

QNetworkRequest LlmClient::makeRequest(const QString& path) const
{
    const QUrl url(m_settings->serverBaseUrl() + path);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const QString key = m_settings->apiKey().trimmed();
    if (!key.isEmpty()) {
        req.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(key).toUtf8());
    }
    req.setTransferTimeout(15000);
    return req;
}

QJsonArray LlmClient::buildMultimodalContent(const QString& text,
                                             const QJsonArray& attachments,
                                             bool localServer)
{
    QJsonArray parts;
    QMimeDatabase mimeDb;

    for (const auto& item : attachments) {
        const QJsonObject att = item.toObject();
        const QString filePath = att.value(QStringLiteral("path")).toString();
        const QString kind = att.value(QStringLiteral("kind")).toString(); // "image" | "video"
        if (filePath.isEmpty() || !QFile::exists(filePath)) {
            continue;
        }

        if (kind == QStringLiteral("video")) {
            QJsonObject vObj;
            if (localServer) {
                vObj.insert(QStringLiteral("url"), filePath);
            } else {
                QFile f(filePath);
                if (f.open(QIODevice::ReadOnly)) {
                    const QString mime = mimeDb.mimeTypeForFile(filePath).name();
                    const QString dataUri = QStringLiteral("data:%1;base64,%2")
                                                .arg(mime, QString::fromLatin1(f.readAll().toBase64()));
                    vObj.insert(QStringLiteral("url"), dataUri);
                }
            }
            QJsonObject part;
            part.insert(QStringLiteral("type"), QStringLiteral("video_url"));
            part.insert(QStringLiteral("video_url"), vObj);
            parts.append(part);
        } else {
            QFile f(filePath);
            if (f.open(QIODevice::ReadOnly)) {
                QString mime = mimeDb.mimeTypeForFile(filePath).name();
                if (!mime.startsWith(QStringLiteral("image/"))) {
                    mime = QStringLiteral("image/png");
                }
                const QString dataUri = QStringLiteral("data:%1;base64,%2")
                                            .arg(mime, QString::fromLatin1(f.readAll().toBase64()));
                QJsonObject imgUrl;
                imgUrl.insert(QStringLiteral("url"), dataUri);
                QJsonObject part;
                part.insert(QStringLiteral("type"), QStringLiteral("image_url"));
                part.insert(QStringLiteral("image_url"), imgUrl);
                parts.append(part);
            }
        }
    }

    if (!text.isEmpty()) {
        QJsonObject txt;
        txt.insert(QStringLiteral("type"), QStringLiteral("text"));
        txt.insert(QStringLiteral("text"), text);
        parts.append(txt);
    }
    return parts;
}

void LlmClient::sendChatCompletion(const QJsonArray& messages, const ChatRequestOptions& opts)
{
    abort();

    QJsonObject body;
    body.insert(QStringLiteral("model"), m_settings->modelAlias());
    body.insert(QStringLiteral("messages"), messages);
    body.insert(QStringLiteral("stream"), true);
    QJsonObject streamOpts;
    streamOpts.insert(QStringLiteral("include_usage"), true);
    body.insert(QStringLiteral("stream_options"), streamOpts);
    body.insert(QStringLiteral("temperature"), opts.temperature);
    body.insert(QStringLiteral("top_p"), opts.topP);
    body.insert(QStringLiteral("top_k"), opts.topK);
    // max_tokens = 0 tells Basalt-Ada to use the entire remaining context window (full model capacity)
    body.insert(QStringLiteral("max_tokens"), opts.maxTokens > 0 ? opts.maxTokens : 0);

    if (opts.reasoningEffort == QStringLiteral("off") || opts.reasoningEffort == QStringLiteral("none")) {
        body.insert(QStringLiteral("reasoning_effort"), QStringLiteral("none"));
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), false);
        body.insert(QStringLiteral("chat_template_kwargs"), kw);
    } else if (!opts.reasoningEffort.isEmpty()) {
        body.insert(QStringLiteral("reasoning_effort"), opts.reasoningEffort);
        body.insert(QStringLiteral("reasoning_budget_tokens"), 0); // 0 = sem teto artificial de pensamento
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), true);
        kw.insert(QStringLiteral("preserve_reasoning"), true);
        body.insert(QStringLiteral("chat_template_kwargs"), kw);
    }

    if (!opts.tools.isEmpty()) {
        body.insert(QStringLiteral("tools"), opts.tools);
        body.insert(QStringLiteral("tool_choice"), QStringLiteral("auto"));
    }

    QNetworkRequest req = makeRequest(QStringLiteral("/v1/chat/completions"));
    req.setTransferTimeout(0); // Long streaming generations may pause during prompt prefill

    m_sse.reset();
    m_approxChunks = 0;
    m_aborted = false;
    m_timer.restart();

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    m_activeReply = m_nam.post(req, payload);
    emit streamStarted();

    connect(m_activeReply, &QNetworkReply::readyRead, this, [this]() {
        if (!m_activeReply) return;
        const QByteArray data = m_activeReply->readAll();
        const auto events = m_sse.feed(data);
        const qint64 elapsed = m_timer.elapsed();
        for (const auto& ev : events) {
            switch (ev.type) {
                case SseParser::DeltaEvent::ReasoningDelta:
                    ++m_approxChunks;
                    emit reasoningDelta(ev.text);
                    break;
                case SseParser::DeltaEvent::ContentDelta:
                    ++m_approxChunks;
                    emit contentDelta(ev.text);
                    break;
                case SseParser::DeltaEvent::ToolCallUpdate:
                    ++m_approxChunks;
                    emit toolCallsUpdated(m_sse.result().toolCalls);
                    break;
                case SseParser::DeltaEvent::Error:
                    emit streamError(ev.text);
                    break;
                default:
                    break;
            }
        }
        if (elapsed > 50 && m_approxChunks > 0) {
            double tps = m_sse.result().serverTokPerSec;
            if (tps <= 0.0) {
                tps = (static_cast<double>(m_approxChunks) * 1000.0) / static_cast<double>(elapsed);
            }
            emit streamMetrics(tps, elapsed, m_approxChunks);
        }
    });

    connect(m_activeReply, &QNetworkReply::finished, this, [this]() {
        QNetworkReply* reply = m_activeReply;
        m_activeReply = nullptr;
        if (!reply) return;

        const qint64 elapsed = m_timer.elapsed();
        const QByteArray tail = (!m_aborted && reply->isOpen()) ? reply->readAll() : QByteArray();
        if (!tail.isEmpty()) {
            const auto events = m_sse.feed(tail);
            for (const auto& ev : events) {
                if (ev.type == SseParser::DeltaEvent::ReasoningDelta) emit reasoningDelta(ev.text);
                else if (ev.type == SseParser::DeltaEvent::ContentDelta) emit contentDelta(ev.text);
                else if (ev.type == SseParser::DeltaEvent::ToolCallUpdate) emit toolCallsUpdated(m_sse.result().toolCalls);
                else if (ev.type == SseParser::DeltaEvent::Error) emit streamError(ev.text);
            }
        }

        const auto err = reply->error();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (m_aborted) {
            SseResult res = m_sse.result();
            res.finishReason = QStringLiteral("aborted");
            const double tps = elapsed > 0 ? (static_cast<double>(m_approxChunks) * 1000.0 / elapsed) : 0.0;
            emit streamFinished(res, tps, elapsed);
            return;
        }

        if (err != QNetworkReply::NoError && !m_sse.result().done && m_sse.result().content.isEmpty() && m_sse.result().reasoning.isEmpty() && m_sse.result().toolCalls.isEmpty()) {
            const QString msg = httpCode > 0
                ? QStringLiteral("HTTP %1: %2").arg(httpCode).arg(errStr)
                : errStr;
            emit streamError(msg);
            return;
        }

        const SseResult& res = m_sse.result();
        double tps = res.serverTokPerSec;
        if (tps <= 0.0 && elapsed > 0) {
            const int toks = res.completionTokens > 0 ? res.completionTokens : m_approxChunks;
            tps = (static_cast<double>(toks) * 1000.0) / static_cast<double>(elapsed);
        }
        emit streamFinished(res, tps, elapsed);
    });
}

void LlmClient::abort()
{
    if (m_activeReply) {
        m_aborted = true;
        m_activeReply->abort();
    }
}

void LlmClient::trimVram()
{
    QNetworkRequest req = makeRequest(QStringLiteral("/v1/trim"));
    req.setTransferTimeout(10000);
    QNetworkReply* reply = m_nam.post(req, QByteArrayLiteral("{}"));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        reply->deleteLater();
        if (code == 200) {
            emit trimCompleted(true, QStringLiteral("Trim VRAM/RAM concluído (HTTP 200)"));
        } else if (code == 409) {
            emit trimCompleted(false, QStringLiteral("Servidor ocupado em geração (HTTP 409)"));
        } else {
            emit trimCompleted(false, QStringLiteral("Falha no /v1/trim (HTTP %1): %2").arg(code).arg(QString::fromUtf8(raw)));
        }
    });
}

void LlmClient::checkHealth()
{
    QNetworkRequest req = makeRequest(QStringLiteral("/health"));
    req.setTransferTimeout(2500);
    QNetworkReply* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const auto err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError && code == 0) {
            emit healthReceived(false, QJsonObject{});
            return;
        }
        const auto doc = QJsonDocument::fromJson(raw);
        emit healthReceived(code == 200 || code == 503, doc.object());
    });
}

void LlmClient::fetchStatus()
{
    QNetworkRequest req = makeRequest(QStringLiteral("/status"));
    req.setTransferTimeout(2500);
    QNetworkReply* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        reply->deleteLater();
        if (code != 200) {
            emit statusReceived(false, QJsonObject{});
            return;
        }
        emit statusReceived(true, QJsonDocument::fromJson(raw).object());
    });
}

void LlmClient::fetchModels()
{
    QNetworkRequest req = makeRequest(QStringLiteral("/v1/models"));
    req.setTransferTimeout(3000);
    QNetworkReply* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        reply->deleteLater();
        QStringList models;
        if (code == 200) {
            const auto doc = QJsonDocument::fromJson(raw);
            const auto arr = doc.object().value(QStringLiteral("data")).toArray();
            for (const auto& item : arr) {
                const QString id = item.toObject().value(QStringLiteral("id")).toString();
                if (!id.isEmpty()) models.append(id);
            }
            emit modelsReceived(true, models);
        } else {
            emit modelsReceived(false, models);
        }
    });
}

} // namespace dfdx
