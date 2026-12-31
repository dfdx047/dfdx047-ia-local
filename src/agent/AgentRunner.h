// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "agent/ToolRegistry.h"
#include "core/ActivityTracker.h"
#include "core/ArtifactManager.h"
#include "core/MemoryManager.h"
#include "network/SseParser.h"
#include "network/WebTools.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVector>
#include <atomic>
#include <cstdint>
#include <functional>

namespace dfdx {

class AgentRunner : public QObject {
    Q_OBJECT
public:
    struct Context {
        qint64 chatId = 0;
        std::optional<int64_t> projectId;
        QString workingDir;
        MemoryMode memoryMode = MemoryMode::GlobalOnly;
        PermissionMode permissionMode = PermissionMode::ReadFreeAskWriteShell;
        QString executionMode;
        bool mdSummaryEnabled = false;
        bool syncMarkdownArtifacts = true;
        int defaultShellTimeoutSec = 60;
        int maxOutputBytes = 12 * 1024;
    };

    explicit AgentRunner(MemoryManager* memory,
                         WebTools* web,
                         ArtifactManager* artifacts = nullptr,
                         ActivityTracker* activity = nullptr,
                         QObject* parent = nullptr);
    ~AgentRunner() override;

    void setArtifactManager(ArtifactManager* artifacts) { m_artifacts = artifacts; }
    void setActivityTracker(ActivityTracker* activity) { m_activity = activity; }

    void reset();
    bool isBusy() const { return m_busy; }
    qint64 activeProcessPid() const;

    void startBatch(const QVector<ToolCallAcc>& calls,
                    const Context& ctx,
                    std::function<void(const QVector<ToolCallState>& states, const QVector<QPair<QString, QString>>& sources)> onUpdate,
                    std::function<void(const QJsonArray& toolResultMessages)> onBatchComplete);

    Q_INVOKABLE void approvePending(const QString& toolCallId);
    Q_INVOKABLE void denyPending(const QString& toolCallId);

signals:
    void pendingApprovalChanged(bool waiting);

private:
    struct AsyncToolOutcome {
        bool ok = true;
        QString summary;
        QString output;
        QString resolvedPath;
        bool existedBefore = true;
        QString beforeContent;
        QString afterContent;
        QJsonObject meta;
    };

    void processNext();
    void executeCurrentTool();
    void startManagedProcess(const QString& program,
                             const QStringList& arguments,
                             const QString& workingDir,
                             int timeoutSec,
                             bool isRipgrep,
                             const QString& resolvedPath);
    void killActiveProcessAsync(bool immediateKill = false);
    void finishCurrentTool(const QString& status,
                           const QString& summary,
                           const QString& output,
                           const QString& resolvedPath = QString(),
                           bool existedBefore = true,
                           const QString& beforeContent = QString(),
                           const QString& afterContent = QString(),
                           const QJsonObject& meta = {});
    void completeBatch();

    static QString execReadFile(const QJsonObject& args, const QString& workingDir, int maxBytes);
    static QString execWriteFile(const QJsonObject& args, const QString& workingDir);
    static QString execEditFile(const QJsonObject& args, const QString& workingDir);
    static QString execListDir(const QJsonObject& args, const QString& workingDir);
    QString execSaveMemory(const QJsonObject& args) const;
    QString execArtifact(const QJsonObject& args, QJsonObject& metaOut) const;
    QString execExportFile(const QJsonObject& args, QJsonObject& metaOut) const;
    QString execPresentImage(const QJsonObject& args, QJsonObject& metaOut) const;

    MemoryManager* m_memory = nullptr;
    WebTools* m_web = nullptr;
    ArtifactManager* m_artifacts = nullptr;
    ActivityTracker* m_activity = nullptr;

    Context m_ctx;
    QVector<ToolCallState> m_states;
    QVector<QPair<QString, QString>> m_sources;
    int m_currentIdx = -1;
    bool m_busy = false;
    std::atomic<bool> m_aborted{false};
    std::atomic<uint64_t> m_generation{0};
    QPointer<QProcess> m_activeProcess;
    qint64 m_activeProcessPid = 0;
    QElapsedTimer m_toolTimer;

    std::function<void(const QVector<ToolCallState>&, const QVector<QPair<QString, QString>>&)> m_onUpdate;
    std::function<void(const QJsonArray&)> m_onComplete;
};

} // namespace dfdx
