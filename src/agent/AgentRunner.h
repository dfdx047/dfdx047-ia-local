#pragma once

#include "agent/ToolRegistry.h"
#include "core/MemoryManager.h"
#include "network/SseParser.h"
#include "network/WebTools.h"

#include <QJsonArray>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVector>
#include <functional>

namespace dfdx {

class AgentRunner : public QObject {
    Q_OBJECT
public:
    struct Context {
        std::optional<int64_t> projectId;
        QString workingDir;
        MemoryMode memoryMode = MemoryMode::GlobalOnly;
        PermissionMode permissionMode = PermissionMode::ReadFreeAskWriteShell;
        QString executionMode;
    };

    explicit AgentRunner(MemoryManager* memory, WebTools* web, QObject* parent = nullptr);

    void reset();
    void startBatch(const QVector<ToolCallAcc>& calls,
                    const Context& ctx,
                    std::function<void(const QVector<ToolCallState>& states, const QVector<QPair<QString, QString>>& sources)> onUpdate,
                    std::function<void(const QJsonArray& toolResultMessages)> onBatchComplete);

    Q_INVOKABLE void approvePending(const QString& toolCallId);
    Q_INVOKABLE void denyPending(const QString& toolCallId);

signals:
    void pendingApprovalChanged(bool waiting);

private:
    void processNext();
    void executeCurrentTool();
    void finishCurrentTool(const QString& status, const QString& summary, const QString& output);
    void completeBatch();

    QString execReadFile(const QJsonObject& args) const;
    QString execWriteFile(const QJsonObject& args) const;
    QString execEditFile(const QJsonObject& args) const;
    QString execListDir(const QJsonObject& args) const;
    QString execSearchText(const QJsonObject& args) const;
    QString execSaveMemory(const QJsonObject& args) const;

    MemoryManager* m_memory = nullptr;
    WebTools* m_web = nullptr;

    Context m_ctx;
    QVector<ToolCallState> m_states;
    QVector<QPair<QString, QString>> m_sources;
    int m_currentIdx = -1;
    bool m_aborted = false;
    QPointer<QProcess> m_activeProcess;

    std::function<void(const QVector<ToolCallState>&, const QVector<QPair<QString, QString>>&)> m_onUpdate;
    std::function<void(const QJsonArray&)> m_onComplete;
};

} // namespace dfdx
