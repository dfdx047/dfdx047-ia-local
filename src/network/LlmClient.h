// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "network/SseParser.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <cstdint>
#include <functional>
#include <memory>

namespace dfdx {

struct ChatRequestOptions {
    QString reasoningEffort = QStringLiteral("high");
    QString activeEngine; // "qwen4" | "glimmer" | ""
    double temperature = 0.60;
    double topP = 0.90;
    int topK = 20;
    int maxTokens = 0; // 0 = ilimitado (usa 100% da janela restante do modelo)
    int contextLimit = 262144;
    QJsonArray tools;
};

class LlmClient : public QObject {
    Q_OBJECT
public:
    explicit LlmClient(AppSettings* settings, QObject* parent = nullptr);

    void sendChatCompletion(const QJsonArray& messages, const ChatRequestOptions& opts);
    void abort();
    bool isStreaming() const { return m_activeReply != nullptr; }

    void requestCompactionSummary(const QJsonArray& messages,
                                  int timeoutMs,
                                  std::function<void(bool ok, const QString& summary, const QString& error)> callback,
                                  const QString& activeEngine = QString());
    void abortCompaction();
    bool isCompactionRequestActive() const { return m_compactionReply != nullptr; }

    void trimVram(bool silent = false);
    void trimVramBounded(int maxWaitMs, std::function<void()> onDone);
    void abortTrim();
    void checkHealth();
    void fetchStatus();
    void fetchModels();

    static int approxTokensForChars(qint64 chars);
    static int estimateMessageTokens(const QJsonObject& msg);
    static int estimatePayloadTokens(const QJsonArray& messages, const QJsonArray& tools = {});
    static QString condenseToolOutputOneLine(const QString& toolName, const QString& rawOutput);
    static QJsonArray enforceContextCeiling(const QJsonArray& messages,
                                            const QJsonArray& tools,
                                            int effectiveContextLimit);

    static bool hasMultimodalAttachments(const QJsonArray& attachments);
    static QString formatAttachmentsForPrompt(const QString& text,
                                              const QJsonArray& attachments);
    static QJsonArray buildMultimodalContent(const QString& text,
                                             const QJsonArray& attachments,
                                             bool localServer);

signals:
    void streamStarted();
    void reasoningDelta(const QString& text);
    void contentDelta(const QString& text);
    void toolCallsUpdated(const QVector<dfdx::ToolCallAcc>& calls);
    void usageReceived(int promptTokens, int completionTokens, int cachedTokens, int reasoningTokens);
    void streamMetrics(double tokPerSec, qint64 elapsedMs, int approxTokens);
    void streamFinished(const dfdx::SseResult& result, double tokPerSec, qint64 elapsedMs);
    void streamError(const QString& message);

    void healthReceived(bool ok, const QJsonObject& body);
    void statusReceived(bool ok, const QJsonObject& body);
    void trimCompleted(bool ok, const QString& message);
    void modelsReceived(bool ok, const QStringList& models);
    void modelsInfoReceived(bool ok,
                            const QStringList& models,
                            int contextLength,
                            const QString& architecture,
                            const QString& statusValue);

private:
    QNetworkRequest makeRequest(const QString& path) const;

    AppSettings* m_settings = nullptr;
    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_activeReply;
    std::shared_ptr<bool> m_activeReplyAborted;
    uint64_t m_streamGen = 0;
    QPointer<QNetworkReply> m_compactionReply;
    std::shared_ptr<bool> m_compactionReplyAborted;
    uint64_t m_compactionGen = 0;
    QPointer<QNetworkReply> m_trimReply;
    QPointer<QTimer> m_trimTimer;
    std::shared_ptr<bool> m_trimCancelled;
    SseParser m_sse;
    QElapsedTimer m_timer;
    int m_approxChunks = 0;
    bool m_aborted = false;
};

} // namespace dfdx
