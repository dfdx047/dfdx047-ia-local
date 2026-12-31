// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/LlmClient.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <memory>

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

namespace {
QString formatSizeFallback(qint64 bytes)
{
    if (bytes >= 1024 * 1024) {
        return QStringLiteral("%1 MiB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1).replace(QLatin1Char('.'), QLatin1Char(','));
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KiB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1).replace(QLatin1Char('.'), QLatin1Char(','));
    }
    return QStringLiteral("%1 B").arg(bytes);
}

QString safeCodeFence(const QString& body)
{
    if (!body.contains(QStringLiteral("```"))) {
        return QStringLiteral("```");
    }
    if (!body.contains(QStringLiteral("````"))) {
        return QStringLiteral("````");
    }
    return QStringLiteral("`````");
}

struct AtomicGroup {
    int startIdx = 0;
    int endIdx = 0; // exclusive
};

QVector<AtomicGroup> buildAtomicMessageGroups(const QJsonArray& messages, int startFrom)
{
    QVector<AtomicGroup> groups;
    int i = startFrom;
    const int n = messages.size();
    while (i < n) {
        const QJsonObject obj = messages.at(i).toObject();
        const QString role = obj.value(QStringLiteral("role")).toString();
        if (role == QStringLiteral("assistant") && !obj.value(QStringLiteral("tool_calls")).toArray().isEmpty()) {
            int j = i + 1;
            while (j < n && messages.at(j).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
                ++j;
            }
            groups.append({i, j});
            i = j;
        } else {
            groups.append({i, i + 1});
            ++i;
        }
    }
    return groups;
}

QString truncateHeadTail(const QString& text, int maxChars)
{
    if (maxChars <= 0) return QString();
    if (text.size() <= maxChars) return text;
    const QString marker = QStringLiteral("\n\n[... conteúdo truncado automaticamente para respeitar o limite de contexto efetivo ...]\n\n");
    if (maxChars <= marker.size() + 32) {
        return text.left(maxChars);
    }
    const int avail = maxChars - marker.size();
    const int head = (avail * 2) / 3;
    const int tail = avail - head;
    return text.left(head) + marker + text.right(tail);
}
} // namespace

int LlmClient::approxTokensForChars(qint64 chars)
{
    if (chars <= 0) return 0;
    // Conservative ~3.8 chars/token for mixed PT-BR / code
    return static_cast<int>((chars * 10 + 37) / 38);
}

int LlmClient::estimateMessageTokens(const QJsonObject& msg)
{
    qint64 chars = msg.value(QStringLiteral("role")).toString().size();
    int extra = 12;

    const QJsonValue contentVal = msg.value(QStringLiteral("content"));
    if (contentVal.isString()) {
        chars += contentVal.toString().size();
    } else if (contentVal.isArray()) {
        const QJsonArray parts = contentVal.toArray();
        for (const auto& p : parts) {
            const QJsonObject po = p.toObject();
            const QString type = po.value(QStringLiteral("type")).toString();
            if (type == QStringLiteral("text")) {
                chars += po.value(QStringLiteral("text")).toString().size();
            } else if (type == QStringLiteral("image_url")) {
                extra += 512;
            } else if (type == QStringLiteral("video_url")) {
                extra += 1536;
            }
        }
    }

    const QString reasoning = msg.value(QStringLiteral("reasoning_content")).toString();
    if (!reasoning.isEmpty()) {
        chars += reasoning.size();
    }

    const QJsonArray toolCalls = msg.value(QStringLiteral("tool_calls")).toArray();
    if (!toolCalls.isEmpty()) {
        chars += QJsonDocument(toolCalls).toJson(QJsonDocument::Compact).size();
    }

    const QString toolCallId = msg.value(QStringLiteral("tool_call_id")).toString();
    if (!toolCallId.isEmpty()) {
        chars += toolCallId.size() + 8;
    }

    return approxTokensForChars(chars) + extra;
}

int LlmClient::estimatePayloadTokens(const QJsonArray& messages, const QJsonArray& tools)
{
    int total = 24;
    if (!tools.isEmpty()) {
        total += tools.size() * 90;
    }
    for (const auto& item : messages) {
        total += estimateMessageTokens(item.toObject());
    }
    return total;
}

QString LlmClient::condenseToolOutputOneLine(const QString& toolName, const QString& rawOutput)
{
    const QString trimmed = rawOutput.trimmed();
    if (trimmed.isEmpty()) {
        return QStringLiteral("[saída de tool compactada: %1 (vazia)]").arg(toolName.isEmpty() ? QStringLiteral("tool") : toolName);
    }
    const QString firstLine = trimmed.section(QLatin1Char('\n'), 0, 0).simplified().left(120);
    const QString label = toolName.isEmpty() ? QStringLiteral("tool") : toolName;
    return QStringLiteral("[saída de tool compactada: %1 · %2 chars · \"%3\"]")
        .arg(label)
        .arg(rawOutput.size())
        .arg(firstLine);
}

QJsonArray LlmClient::enforceContextCeiling(const QJsonArray& messages,
                                            const QJsonArray& tools,
                                            int effectiveContextLimit)
{
    if (effectiveContextLimit <= 0 || messages.isEmpty()) {
        return messages;
    }
    if (estimatePayloadTokens(messages, tools) <= effectiveContextLimit) {
        return messages;
    }

    QJsonArray out = messages;

    // 1. Condense large tool results to 1-line summaries while preserving assistant(tool_calls) -> tool pairs
    for (int i = 0; i < out.size(); ++i) {
        QJsonObject obj = out.at(i).toObject();
        if (obj.value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
            const QString content = obj.value(QStringLiteral("content")).toString();
            if (content.size() > 360) {
                const QString name = obj.value(QStringLiteral("name")).toString(
                    obj.value(QStringLiteral("tool_call_id")).toString());
                obj.insert(QStringLiteral("content"), condenseToolOutputOneLine(name, content));
                out[i] = obj;
            }
        }
    }
    if (estimatePayloadTokens(out, tools) <= effectiveContextLimit) {
        return out;
    }

    // 2. Strip historical reasoning_content (excluding last message)
    for (int i = 0; i + 1 < out.size(); ++i) {
        QJsonObject obj = out.at(i).toObject();
        if (obj.contains(QStringLiteral("reasoning_content"))) {
            obj.remove(QStringLiteral("reasoning_content"));
            out[i] = obj;
        }
    }
    if (estimatePayloadTokens(out, tools) <= effectiveContextLimit) {
        return out;
    }

    // 3. Drop oldest atomic groups after index 0 (system) without ever splitting assistant(tool_calls) -> tool pairs
    const int fixedPrefix = (!out.isEmpty() && out.at(0).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("system")) ? 1 : 0;
    QVector<AtomicGroup> groups = buildAtomicMessageGroups(out, fixedPrefix);
    int firstKeepGroup = 0;
    while (firstKeepGroup + 1 < groups.size()) {
        QJsonArray candidate;
        for (int i = 0; i < fixedPrefix; ++i) {
            candidate.append(out.at(i));
        }
        // Avoid starting with an orphan tool message
        while (firstKeepGroup + 1 < groups.size()
               && out.at(groups.at(firstKeepGroup).startIdx).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("tool")) {
            ++firstKeepGroup;
        }
        for (int g = firstKeepGroup; g < groups.size(); ++g) {
            for (int k = groups.at(g).startIdx; k < groups.at(g).endIdx; ++k) {
                candidate.append(out.at(k));
            }
        }
        if (estimatePayloadTokens(candidate, tools) <= effectiveContextLimit) {
            out = candidate;
            return out;
        }
        ++firstKeepGroup;
    }

    // Rebuild with only system + last atomic group
    {
        QJsonArray minimal;
        for (int i = 0; i < fixedPrefix; ++i) {
            minimal.append(out.at(i));
        }
        if (!groups.isEmpty()) {
            const auto& lastGrp = groups.last();
            for (int k = lastGrp.startIdx; k < lastGrp.endIdx; ++k) {
                minimal.append(out.at(k));
            }
        }
        out = minimal;
    }

    if (estimatePayloadTokens(out, tools) <= effectiveContextLimit) {
        return out;
    }

    // 4. Last-resort deterministic trim of oversized content inside the minimal payload
    for (int i = out.size() - 1; i >= 0 && estimatePayloadTokens(out, tools) > effectiveContextLimit; --i) {
        QJsonObject obj = out.at(i).toObject();
        if (obj.contains(QStringLiteral("reasoning_content"))) {
            obj.remove(QStringLiteral("reasoning_content"));
            out[i] = obj;
            if (estimatePayloadTokens(out, tools) <= effectiveContextLimit) break;
        }
        const int excessTokens = estimatePayloadTokens(out, tools) - effectiveContextLimit + 64;
        const QJsonValue cv = obj.value(QStringLiteral("content"));
        if (cv.isString()) {
            const QString s = cv.toString();
            const int targetChars = qMax(256, s.size() - excessTokens * 4);
            if (targetChars < s.size()) {
                obj.insert(QStringLiteral("content"), truncateHeadTail(s, targetChars));
                out[i] = obj;
            }
        } else if (cv.isArray()) {
            QJsonArray parts = cv.toArray();
            for (int p = parts.size() - 1; p >= 0 && estimatePayloadTokens(out, tools) > effectiveContextLimit; --p) {
                QJsonObject po = parts.at(p).toObject();
                if (po.value(QStringLiteral("type")).toString() == QStringLiteral("text")) {
                    const QString s = po.value(QStringLiteral("text")).toString();
                    const int ex = estimatePayloadTokens(out, tools) - effectiveContextLimit + 64;
                    const int targetChars = qMax(256, s.size() - ex * 4);
                    if (targetChars < s.size()) {
                        po.insert(QStringLiteral("text"), truncateHeadTail(s, targetChars));
                        parts[p] = po;
                        obj.insert(QStringLiteral("content"), parts);
                        out[i] = obj;
                    }
                }
            }
        }
    }

    return out;
}

bool LlmClient::hasMultimodalAttachments(const QJsonArray& attachments)
{
    for (const auto& item : attachments) {
        const QString kind = item.toObject().value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("image") || kind == QStringLiteral("video")) {
            return true;
        }
    }
    return false;
}

QString LlmClient::formatAttachmentsForPrompt(const QString& text,
                                              const QJsonArray& attachments)
{
    QStringList blocks;
    for (const auto& item : attachments) {
        const QJsonObject att = item.toObject();
        const QString kind = att.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("image") || kind == QStringLiteral("video")) {
            continue;
        }

        const QString path = att.value(QStringLiteral("path")).toString();
        const QString name = att.value(QStringLiteral("name")).toString();
        const qint64 sizeBytes = att.value(QStringLiteral("sizeBytes")).toVariant().toLongLong();
        QString sizeText = att.value(QStringLiteral("sizeText")).toString();
        if (sizeText.isEmpty() && sizeBytes > 0) {
            sizeText = formatSizeFallback(sizeBytes);
        }

        if (kind == QStringLiteral("folder")) {
            blocks.append(QStringLiteral("[Pasta referenciada no disco: \"%1\" — use list_dir / search_text / read_file se precisar explorar]")
                              .arg(path));
            continue;
        }

        const QString attachMode = att.value(QStringLiteral("attachMode")).toString();
        if (kind == QStringLiteral("file") && attachMode == QStringLiteral("content")) {
            QString content = att.value(QStringLiteral("content")).toString();
            if (content.isEmpty() && !path.isEmpty() && QFileInfo::exists(path)) {
                QFile f(path);
                if (f.open(QIODevice::ReadOnly)) {
                    constexpr qint64 HardCap = 2 * 1024 * 1024;
                    content = QString::fromUtf8(f.read(HardCap));
                }
            }
            const QString ext = QFileInfo(path).suffix().toLower();
            const QString fence = safeCodeFence(content);
            const QString header = sizeText.isEmpty()
                ? QStringLiteral("[Arquivo anexado (Conteúdo): \"%1\" | Caminho: \"%2\"]").arg(name, path)
                : QStringLiteral("[Arquivo anexado (Conteúdo): \"%1\" | Caminho: \"%2\" (%3)]").arg(name, path, sizeText);
            blocks.append(QStringLiteral("%1\n%2%3\n%4\n%2").arg(header, fence, ext, content));
        } else {
            const QString sizePart = sizeText.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(sizeText);
            blocks.append(QStringLiteral("[Arquivo referenciado no disco: \"%1\"%2 — use read_file / search_text se precisar ler trechos]")
                              .arg(path, sizePart));
        }
    }

    if (blocks.isEmpty()) {
        return text;
    }

    const QString joined = blocks.join(QStringLiteral("\n\n"));
    if (text.trimmed().isEmpty()) {
        return joined;
    }
    return text + QStringLiteral("\n\n") + joined;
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
        const QString kind = att.value(QStringLiteral("kind")).toString(); // "image" | "video" | "file" | "folder"
        if (kind != QStringLiteral("image") && kind != QStringLiteral("video")) {
            continue;
        }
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

    const QString combinedText = formatAttachmentsForPrompt(text, attachments);
    if (!combinedText.isEmpty()) {
        QJsonObject txt;
        txt.insert(QStringLiteral("type"), QStringLiteral("text"));
        txt.insert(QStringLiteral("text"), combinedText);
        parts.append(txt);
    }
    return parts;
}

void LlmClient::sendChatCompletion(const QJsonArray& messages, const ChatRequestOptions& opts)
{
    abort();

    // Hard invariant: NEVER dispatch a request to /v1/chat/completions estimated above effectiveContextLimit
    const QJsonArray safeMessages = (opts.contextLimit > 0)
        ? enforceContextCeiling(messages, opts.tools, opts.contextLimit)
        : messages;

    QJsonObject body;
    body.insert(QStringLiteral("model"), m_settings->modelAlias());
    body.insert(QStringLiteral("messages"), safeMessages);
    body.insert(QStringLiteral("stream"), true);
    QJsonObject streamOpts;
    streamOpts.insert(QStringLiteral("include_usage"), true);
    body.insert(QStringLiteral("stream_options"), streamOpts);
    body.insert(QStringLiteral("temperature"), qBound(0.0, opts.temperature, 2.0));
    body.insert(QStringLiteral("top_p"), qBound(0.01, opts.topP, 1.0));
    body.insert(QStringLiteral("top_k"), qMax(0, opts.topK));
    const bool isGlimmer = (opts.activeEngine.trimmed().toLower() == QStringLiteral("glimmer"));
    // max_tokens = 0 tells Basalt-Ada to use the entire remaining context window (full model capacity).
    // On Muse Glimmer 1.5, reasoning_content is always active even at effort="low" (~200-350 tok),
    // so guard tiny finite max_tokens caps (< 512) to avoid empty answers cut off mid-thought.
    int effectiveMaxTokens = opts.maxTokens > 0 ? opts.maxTokens : 0;
    if (isGlimmer && effectiveMaxTokens > 0 && effectiveMaxTokens < 512) {
        effectiveMaxTokens = 512;
    }
    body.insert(QStringLiteral("max_tokens"), effectiveMaxTokens);

    QString effort = opts.reasoningEffort.trimmed().toLower();
    if (isGlimmer) {
        // Muse Glimmer 1.5 has no real thinking-off mode; valid levels are low/medium/high/xhigh
        if (effort.isEmpty() || effort == QStringLiteral("off") || effort == QStringLiteral("none")) {
            effort = QStringLiteral("low");
        }
        body.insert(QStringLiteral("reasoning_effort"), effort);
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), true);
        kw.insert(QStringLiteral("preserve_reasoning"), false);
        body.insert(QStringLiteral("chat_template_kwargs"), kw);
    } else if (effort == QStringLiteral("off") || effort == QStringLiteral("none")) {
        body.insert(QStringLiteral("reasoning_effort"), QStringLiteral("none"));
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), false);
        body.insert(QStringLiteral("chat_template_kwargs"), kw);
    } else if (!effort.isEmpty()) {
        if (opts.activeEngine.trimmed().toLower() == QStringLiteral("qwen4") && effort == QStringLiteral("medium")) {
            effort = QStringLiteral("high");
        }
        body.insert(QStringLiteral("reasoning_effort"), effort);
        // NOTE: Do NOT send reasoning_budget_tokens=0! In Basalt-Ada, an explicit 0 opts out of
        // built-in answer-room=auto protection, causing finite max_tokens (e.g. 8192) to exhaust
        // entirely inside <think> with finish_reason=length and zero answer/tool_calls.
        // Omitting reasoning_budget_tokens keeps unlimited thinking when max_tokens=0 (~196k tok)
        // while guaranteeing automatic wrap-up before hitting any finite max_tokens cap.
        QJsonObject kw;
        kw.insert(QStringLiteral("enable_thinking"), true);
        // Keep reasoning within the active multi-step turn (after last user msg),
        // while letting Qwen4 strip stale historical thinking from older completed user turns.
        kw.insert(QStringLiteral("preserve_reasoning"), false);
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

    const uint64_t reqGen = ++m_streamGen;
    auto replyAborted = std::make_shared<bool>(false);
    m_activeReplyAborted = replyAborted;

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = m_nam.post(req, payload);
    m_activeReply = reply;
    emit streamStarted();

    connect(reply, &QNetworkReply::readyRead, this, [this, reply, reqGen, replyAborted]() {
        if (!reply || reply != m_activeReply || reqGen != m_streamGen || *replyAborted) return;
        const QByteArray data = reply->readAll();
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
                case SseParser::DeltaEvent::UsageOrTimings: {
                    const auto& r = m_sse.result();
                    if (r.promptTokens > 0 || r.completionTokens > 0) {
                        emit usageReceived(r.promptTokens, r.completionTokens, r.cachedTokens, r.reasoningTokens);
                    }
                    break;
                }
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

    connect(reply, &QNetworkReply::finished, this, [this, reply, reqGen, replyAborted]() {
        if (!reply) return;
        const bool isCurrent = (reply == m_activeReply && reqGen == m_streamGen);
        if (isCurrent) {
            m_activeReply = nullptr;
            m_activeReplyAborted.reset();
        } else {
            // Stale aborted reply finishing asynchronously after a newer request started (e.g. Force Send)
            reply->deleteLater();
            return;
        }

        const bool wasAborted = (*replyAborted || m_aborted);
        const qint64 elapsed = m_timer.elapsed();
        const QByteArray tail = (!wasAborted && reply->isOpen()) ? reply->readAll() : QByteArray();
        if (!tail.isEmpty()) {
            const auto events = m_sse.feed(tail);
            for (const auto& ev : events) {
                if (ev.type == SseParser::DeltaEvent::ReasoningDelta) emit reasoningDelta(ev.text);
                else if (ev.type == SseParser::DeltaEvent::ContentDelta) emit contentDelta(ev.text);
                else if (ev.type == SseParser::DeltaEvent::ToolCallUpdate) emit toolCallsUpdated(m_sse.result().toolCalls);
                else if (ev.type == SseParser::DeltaEvent::UsageOrTimings) {
                    const auto& r = m_sse.result();
                    if (r.promptTokens > 0 || r.completionTokens > 0) {
                        emit usageReceived(r.promptTokens, r.completionTokens, r.cachedTokens, r.reasoningTokens);
                    }
                }
                else if (ev.type == SseParser::DeltaEvent::Error) emit streamError(ev.text);
            }
        }

        const auto err = reply->error();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (wasAborted) {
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
    if (m_activeReplyAborted) {
        *m_activeReplyAborted = true;
    }
    if (m_activeReply) {
        m_aborted = true;
        m_activeReply->abort();
    }
}

void LlmClient::abortCompaction()
{
    ++m_compactionGen;
    if (m_compactionReplyAborted) {
        *m_compactionReplyAborted = true;
    }
    QNetworkReply* reply = m_compactionReply;
    m_compactionReply = nullptr;
    m_compactionReplyAborted.reset();
    if (reply) {
        reply->abort();
    }
}

void LlmClient::requestCompactionSummary(const QJsonArray& messages,
                                         int timeoutMs,
                                         std::function<void(bool ok, const QString& summary, const QString& error)> callback,
                                         const QString& activeEngine)
{
    abortCompaction();

    const bool isGlimmer = (activeEngine.trimmed().toLower() == QStringLiteral("glimmer"));

    QJsonObject body;
    body.insert(QStringLiteral("model"), m_settings->modelAlias());
    body.insert(QStringLiteral("messages"), messages);
    body.insert(QStringLiteral("stream"), true);
    body.insert(QStringLiteral("temperature"), 0.2);
    body.insert(QStringLiteral("top_p"), 0.9);
    body.insert(QStringLiteral("max_tokens"), isGlimmer ? 3072 : 1536);
    body.insert(QStringLiteral("reasoning_effort"), isGlimmer ? QStringLiteral("low") : QStringLiteral("none"));
    QJsonObject kw;
    kw.insert(QStringLiteral("enable_thinking"), isGlimmer);
    kw.insert(QStringLiteral("preserve_reasoning"), false);
    body.insert(QStringLiteral("chat_template_kwargs"), kw);
    // Explicitly NO tools in compaction summary call

    QNetworkRequest req = makeRequest(QStringLiteral("/v1/chat/completions"));
    const int effectiveTimeout = qBound(250, timeoutMs > 0 ? timeoutMs : 35000, 120000);
    req.setTransferTimeout(effectiveTimeout);

    const uint64_t reqGen = ++m_compactionGen;
    auto replyAborted = std::make_shared<bool>(false);
    m_compactionReplyAborted = replyAborted;

    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = m_nam.post(req, payload);
    m_compactionReply = reply;

    auto sse = std::make_shared<SseParser>();
    auto rawAccum = std::make_shared<QByteArray>();
    auto timedOut = std::make_shared<bool>(false);
    auto finished = std::make_shared<bool>(false);

    auto* guardTimer = new QTimer(reply);
    guardTimer->setSingleShot(true);
    guardTimer->setInterval(effectiveTimeout);
    connect(guardTimer, &QTimer::timeout, reply, [reply, timedOut]() {
        *timedOut = true;
        if (reply) {
            reply->abort();
        }
    });
    guardTimer->start();

    connect(reply, &QNetworkReply::readyRead, this, [reply, sse, rawAccum, replyAborted]() {
        if (!reply || *replyAborted) return;
        const QByteArray chunk = reply->readAll();
        if (rawAccum->size() < 256 * 1024) {
            rawAccum->append(chunk);
        }
        sse->feed(chunk);
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, reqGen, replyAborted, sse, rawAccum, timedOut, finished, guardTimer, cb = std::move(callback)]() {
        if (*finished) return;
        *finished = true;
        guardTimer->stop();
        if (m_compactionReply == reply) {
            m_compactionReply = nullptr;
            m_compactionReplyAborted.reset();
        }
        const bool wasAborted = (*replyAborted || reqGen != m_compactionGen);
        const QByteArray tail = (!wasAborted && reply->isOpen()) ? reply->readAll() : QByteArray();
        if (!tail.isEmpty()) {
            if (rawAccum->size() < 256 * 1024) {
                rawAccum->append(tail);
            }
            sse->feed(tail);
        }

        const auto err = reply->error();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (*timedOut) {
            if (cb) cb(false, QString(), QStringLiteral("Timeout ao gerar resumo de compactação"));
            return;
        }
        if (wasAborted) {
            if (cb) cb(false, QString(), QStringLiteral("Compactação cancelada"));
            return;
        }

        if (httpCode >= 400) {
            const QString msg = QStringLiteral("HTTP %1: %2").arg(httpCode).arg(errStr);
            if (cb) cb(false, QString(), msg);
            return;
        }

        const bool sseHadError = !sse->result().errorMessage.isEmpty();
        if (sseHadError) {
            if (cb) cb(false, QString(), sse->result().errorMessage);
            return;
        }

        if (err != QNetworkReply::NoError && !sse->result().done) {
            // Connection dropped mid-stream (e.g., Basalt-Ada worker SIGKILL / restart)
            const QString msg = httpCode > 0 ? QStringLiteral("HTTP %1: %2").arg(httpCode).arg(errStr) : errStr;
            if (cb) cb(false, QString(), msg);
            return;
        }

        QString summary = sse->result().content.trimmed();
        if (summary.isEmpty() && !rawAccum->isEmpty()) {
            // Fallback for non-SSE OpenAI JSON response (strictly read `content`, never `reasoning_content`)
            const auto doc = QJsonDocument::fromJson(*rawAccum);
            if (doc.isObject()) {
                const auto choices = doc.object().value(QStringLiteral("choices")).toArray();
                if (!choices.isEmpty()) {
                    summary = choices.at(0).toObject()
                                  .value(QStringLiteral("message")).toObject()
                                  .value(QStringLiteral("content")).toString().trimmed();
                }
            }
        }
        if (!summary.isEmpty()) {
            static const QRegularExpression thinkClosedRe(
                QStringLiteral(R"(<think>[\s\S]*?</think>)"),
                QRegularExpression::CaseInsensitiveOption);
            summary.remove(thinkClosedRe);
            summary = summary.trimmed();
        }

        if (summary.size() < 20) {
            const QString msg = (err != QNetworkReply::NoError)
                ? (httpCode > 0 ? QStringLiteral("HTTP %1: %2").arg(httpCode).arg(errStr) : errStr)
                : QStringLiteral("Resposta vazia ou incompleta ao gerar resumo de compactação");
            if (cb) cb(false, QString(), msg);
            return;
        }

        if (cb) cb(true, summary, QString());
    });
}

void LlmClient::abortTrim()
{
    if (m_trimCancelled) {
        *m_trimCancelled = true;
    }
    if (m_trimTimer) {
        m_trimTimer->stop();
        m_trimTimer->deleteLater();
        m_trimTimer = nullptr;
    }
    QNetworkReply* reply = m_trimReply;
    m_trimReply = nullptr;
    m_trimCancelled.reset();
    if (reply) {
        reply->abort();
    }
}

void LlmClient::trimVramBounded(int maxWaitMs, std::function<void()> onDone)
{
    abortTrim();

    const int capMs = qBound(50, maxWaitMs, 500);
    QNetworkRequest req = makeRequest(QStringLiteral("/v1/trim"));
    req.setTransferTimeout(capMs);

    auto cancelled = std::make_shared<bool>(false);
    auto doneFired = std::make_shared<bool>(false);
    m_trimCancelled = cancelled;

    QNetworkReply* reply = m_nam.post(req, QByteArrayLiteral("{}"));
    m_trimReply = reply;

    auto* capTimer = new QTimer(this);
    capTimer->setSingleShot(true);
    capTimer->setInterval(capMs);
    m_trimTimer = capTimer;

    auto finishOnce = [this, reply, capTimer, cancelled, doneFired, cb = std::move(onDone)]() {
        if (*doneFired) return;
        *doneFired = true;
        if (capTimer) {
            capTimer->stop();
            if (m_trimTimer == capTimer) m_trimTimer = nullptr;
            capTimer->deleteLater();
        }
        if (m_trimReply == reply) {
            m_trimReply = nullptr;
            m_trimCancelled.reset();
        }
        if (*cancelled) return;
        if (cb) cb();
    };

    connect(capTimer, &QTimer::timeout, this, [reply, finishOnce]() {
        if (reply && reply->isRunning()) {
            reply->abort();
        }
        finishOnce();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, finishOnce]() {
        reply->deleteLater();
        finishOnce();
    });
    capTimer->start();
}

void LlmClient::trimVram(bool silent)
{
    QNetworkRequest req = makeRequest(QStringLiteral("/v1/trim"));
    req.setTransferTimeout(silent ? 1500 : 10000);
    QNetworkReply* reply = m_nam.post(req, QByteArrayLiteral("{}"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, silent]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        reply->deleteLater();
        if (silent) {
            return;
        }
        if (code == 200) {
            QString detail = QStringLiteral("Trim VRAM/RAM concluído (HTTP 200)");
            const auto doc = QJsonDocument::fromJson(raw);
            if (doc.isObject()) {
                const auto o = doc.object();
                if (o.contains(QStringLiteral("before_mib")) && o.contains(QStringLiteral("after_mib"))) {
                    const int beforeMib = o.value(QStringLiteral("before_mib")).toInt();
                    const int afterMib = o.value(QStringLiteral("after_mib")).toInt();
                    const int freedMib = afterMib - beforeMib;
                    detail = (freedMib > 0)
                        ? QStringLiteral("Trim VRAM/RAM OK (+%1 MiB livres)").arg(freedMib)
                        : QStringLiteral("Trim VRAM/RAM OK (%1 MiB livres)").arg(afterMib);
                }
            }
            emit trimCompleted(true, detail);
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
        int contextLength = 0;
        QString architecture;
        QString statusValue;
        if (code == 200) {
            const auto doc = QJsonDocument::fromJson(raw);
            const auto arr = doc.object().value(QStringLiteral("data")).toArray();
            const QString wantedAlias = m_settings ? m_settings->modelAlias().trimmed() : QString();
            QJsonObject picked;
            for (const auto& item : arr) {
                const QJsonObject o = item.toObject();
                const QString id = o.value(QStringLiteral("id")).toString();
                if (!id.isEmpty()) models.append(id);
                if (picked.isEmpty() || (!wantedAlias.isEmpty() && id == wantedAlias)) {
                    picked = o;
                }
            }
            if (!picked.isEmpty()) {
                contextLength = picked.value(QStringLiteral("context_length")).toInt(0);
                if (contextLength <= 0) {
                    contextLength = picked.value(QStringLiteral("meta")).toObject().value(QStringLiteral("n_ctx")).toInt(0);
                }
                if (contextLength <= 0) {
                    contextLength = picked.value(QStringLiteral("n_ctx")).toInt(0);
                }
                statusValue = picked.value(QStringLiteral("status")).toObject().value(QStringLiteral("value")).toString().trimmed().toLower();
                const QJsonObject basaltObj = picked.value(QStringLiteral("basalt")).toObject();
                architecture = basaltObj.value(QStringLiteral("architecture")).toString().trimmed().toLower();
                if (architecture.isEmpty()) {
                    const QString idLower = picked.value(QStringLiteral("id")).toString().toLower();
                    const QString modelNameLower = basaltObj.value(QStringLiteral("name")).toString().toLower();
                    if (idLower.contains(QStringLiteral("glimmer")) || modelNameLower.contains(QStringLiteral("glimmer"))) {
                        architecture = QStringLiteral("museglimmer");
                    } else if (idLower.contains(QStringLiteral("qwen")) || modelNameLower.contains(QStringLiteral("qwen"))) {
                        architecture = QStringLiteral("qwen4exp");
                    }
                }
                if (architecture.isEmpty()) {
                    const QJsonArray efforts = picked.value(QStringLiteral("reasoning")).toObject()
                        .value(QStringLiteral("supported_efforts")).toArray();
                    bool hasMedium = false;
                    bool hasOff = false;
                    for (const auto& ev : efforts) {
                        const QString e = ev.toString().trimmed().toLower();
                        if (e == QStringLiteral("medium")) hasMedium = true;
                        if (e == QStringLiteral("off") || e == QStringLiteral("none")) hasOff = true;
                    }
                    if (hasMedium && !hasOff) {
                        architecture = QStringLiteral("museglimmer");
                    } else if (hasOff && !hasMedium) {
                        architecture = QStringLiteral("qwen4exp");
                    }
                }
            }
            emit modelsReceived(true, models);
            emit modelsInfoReceived(true, models, contextLength, architecture, statusValue);
        } else {
            emit modelsReceived(false, models);
            emit modelsInfoReceived(false, models, 0, QString(), QString());
        }
    });
}

} // namespace dfdx
