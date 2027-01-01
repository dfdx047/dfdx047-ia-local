// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace dfdx {

struct ToolCallAcc {
    int index = 0;
    QString id;
    QString name;
    QString arguments;
};

struct SseResult {
    QString content;
    QString reasoning;
    QVector<ToolCallAcc> toolCalls;
    QString finishReason;
    int promptTokens = 0;
    int completionTokens = 0;
    int reasoningTokens = 0;
    int cachedTokens = 0;
    double serverTokPerSec = 0.0;
    bool done = false;
    QString errorMessage;
};

class SseParser {
public:
    struct DeltaEvent {
        enum Type {
            ReasoningDelta,
            ContentDelta,
            ToolCallUpdate,
            UsageOrTimings,
            Finished,
            Error
        };
        Type type = ContentDelta;
        QString text;
        int toolIndex = -1;
        QString toolId;
        QString toolName;
        QString toolArgsDelta;
        QString finishReason;
    };

    void reset();
    QVector<DeltaEvent> feed(const QByteArray& chunk);
    const SseResult& result() const { return m_result; }

private:
    void processDataLine(const QByteArray& payload, QVector<DeltaEvent>& out);

    QByteArray m_buffer;
    SseResult m_result;
};

} // namespace dfdx
