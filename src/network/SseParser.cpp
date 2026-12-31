// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "network/SseParser.h"

#include <QJsonDocument>

namespace dfdx {

void SseParser::reset()
{
    m_buffer.clear();
    m_result = SseResult{};
}

QVector<SseParser::DeltaEvent> SseParser::feed(const QByteArray& chunk)
{
    QVector<DeltaEvent> events;
    m_buffer.append(chunk);

    int pos = 0;
    while (true) {
        const int nl = m_buffer.indexOf('\n', pos);
        if (nl < 0) {
            break;
        }
        QByteArray line = m_buffer.mid(pos, nl - pos);
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        pos = nl + 1;

        if (line.isEmpty() || line.startsWith(':')) {
            continue;
        }
        if (line.startsWith("data:")) {
            QByteArray payload = line.mid(5).trimmed();
            processDataLine(payload, events);
        }
    }

    if (pos > 0) {
        m_buffer.remove(0, pos);
    }
    return events;
}

void SseParser::processDataLine(const QByteArray& payload, QVector<DeltaEvent>& out)
{
    if (payload == "[DONE]") {
        m_result.done = true;
        DeltaEvent ev;
        ev.type = DeltaEvent::Finished;
        ev.finishReason = m_result.finishReason.isEmpty() ? QStringLiteral("stop") : m_result.finishReason;
        out.append(ev);
        return;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();

    if (obj.contains(QStringLiteral("error"))) {
        const QJsonObject errObj = obj.value(QStringLiteral("error")).toObject();
        const QString msg = errObj.value(QStringLiteral("message")).toString(QStringLiteral("Erro desconhecido do servidor"));
        m_result.errorMessage = msg;
        DeltaEvent ev;
        ev.type = DeltaEvent::Error;
        ev.text = msg;
        out.append(ev);
        return;
    }

    bool sawUsageOrTimings = false;
    if (obj.contains(QStringLiteral("usage")) && obj.value(QStringLiteral("usage")).isObject()) {
        const QJsonObject u = obj.value(QStringLiteral("usage")).toObject();
        m_result.promptTokens = u.value(QStringLiteral("prompt_tokens")).toInt(m_result.promptTokens);
        m_result.completionTokens = u.value(QStringLiteral("completion_tokens")).toInt(m_result.completionTokens);
        const QJsonObject pDet = u.value(QStringLiteral("prompt_tokens_details")).toObject();
        m_result.cachedTokens = pDet.value(QStringLiteral("cached_tokens")).toInt(m_result.cachedTokens);
        const QJsonObject cDet = u.value(QStringLiteral("completion_tokens_details")).toObject();
        m_result.reasoningTokens = cDet.value(QStringLiteral("reasoning_tokens")).toInt(m_result.reasoningTokens);
        sawUsageOrTimings = true;
    }

    if (obj.contains(QStringLiteral("timings")) && obj.value(QStringLiteral("timings")).isObject()) {
        const QJsonObject t = obj.value(QStringLiteral("timings")).toObject();
        const double pps = t.value(QStringLiteral("predicted_per_second")).toDouble(0.0);
        if (pps > 0.0) {
            m_result.serverTokPerSec = pps;
        }
        sawUsageOrTimings = true;
    }

    if (sawUsageOrTimings) {
        DeltaEvent ev;
        ev.type = DeltaEvent::UsageOrTimings;
        out.append(ev);
    }

    const QJsonArray choices = obj.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty()) {
        return;
    }
    const QJsonObject c0 = choices.at(0).toObject();
    const QString finish = c0.value(QStringLiteral("finish_reason")).toString();
    if (!finish.isEmpty()) {
        m_result.finishReason = finish;
    }

    const QJsonObject delta = c0.value(QStringLiteral("delta")).toObject();
    if (delta.contains(QStringLiteral("reasoning_content"))) {
        const QString rc = delta.value(QStringLiteral("reasoning_content")).toString();
        if (!rc.isEmpty()) {
            m_result.reasoning += rc;
            DeltaEvent ev;
            ev.type = DeltaEvent::ReasoningDelta;
            ev.text = rc;
            out.append(ev);
        }
    }

    if (delta.contains(QStringLiteral("content"))) {
        const QString ct = delta.value(QStringLiteral("content")).toString();
        if (!ct.isEmpty()) {
            m_result.content += ct;
            DeltaEvent ev;
            ev.type = DeltaEvent::ContentDelta;
            ev.text = ct;
            out.append(ev);
        }
    }

    if (delta.contains(QStringLiteral("tool_calls")) && delta.value(QStringLiteral("tool_calls")).isArray()) {
        const QJsonArray tcArr = delta.value(QStringLiteral("tool_calls")).toArray();
        for (const auto& item : tcArr) {
            const QJsonObject tcObj = item.toObject();
            const int index = tcObj.value(QStringLiteral("index")).toInt(0);
            while (m_result.toolCalls.size() <= index) {
                ToolCallAcc acc;
                acc.index = m_result.toolCalls.size();
                m_result.toolCalls.append(acc);
            }
            ToolCallAcc& acc = m_result.toolCalls[index];
            if (tcObj.contains(QStringLiteral("id"))) {
                const QString id = tcObj.value(QStringLiteral("id")).toString();
                if (!id.isEmpty()) acc.id = id;
            }
            const QJsonObject fn = tcObj.value(QStringLiteral("function")).toObject();
            if (fn.contains(QStringLiteral("name"))) {
                const QString nm = fn.value(QStringLiteral("name")).toString();
                if (!nm.isEmpty()) acc.name = nm;
            }
            const QString argsDelta = fn.value(QStringLiteral("arguments")).toString();
            if (!argsDelta.isEmpty()) {
                acc.arguments += argsDelta;
            }

            DeltaEvent ev;
            ev.type = DeltaEvent::ToolCallUpdate;
            ev.toolIndex = index;
            ev.toolId = acc.id;
            ev.toolName = acc.name;
            ev.toolArgsDelta = argsDelta;
            out.append(ev);
        }
    }
}

} // namespace dfdx
