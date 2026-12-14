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

namespace dfdx {

struct ChatRequestOptions {
    QString reasoningEffort = QStringLiteral("high");
    double temperature = 1.0;
    double topP = 0.95;
    int topK = 20;
    int maxTokens = 8192;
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

    void trimVram();
    void checkHealth();
    void fetchStatus();
    void fetchModels();

    static QJsonArray buildMultimodalContent(const QString& text,
                                             const QJsonArray& attachments,
                                             bool localServer);

signals:
    void streamStarted();
    void reasoningDelta(const QString& text);
    void contentDelta(const QString& text);
    void toolCallsUpdated(const QVector<dfdx::ToolCallAcc>& calls);
    void streamMetrics(double tokPerSec, qint64 elapsedMs, int approxTokens);
    void streamFinished(const dfdx::SseResult& result, double tokPerSec, qint64 elapsedMs);
    void streamError(const QString& message);

    void healthReceived(bool ok, const QJsonObject& body);
    void statusReceived(bool ok, const QJsonObject& body);
    void trimCompleted(bool ok, const QString& message);
    void modelsReceived(bool ok, const QStringList& models);

private:
    QNetworkRequest makeRequest(const QString& path) const;

    AppSettings* m_settings = nullptr;
    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_activeReply;
    SseParser m_sse;
    QElapsedTimer m_timer;
    int m_approxChunks = 0;
    bool m_aborted = false;
};

} // namespace dfdx
