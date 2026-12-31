// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "agent/AgentRunner.h"
#include "core/ActivityTracker.h"
#include "core/AppSettings.h"
#include "core/ArtifactManager.h"
#include "core/ChatTitleGenerator.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/HubClient.h"
#include "network/LlmClient.h"
#include "platform/PlatformBridge.h"

#include <QJsonArray>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <atomic>

namespace dfdx {

class ServerManager;

class AppController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList projects READ projects NOTIFY projectsChanged)
    Q_PROPERTY(QVariantList standaloneChats READ standaloneChats NOTIFY chatsChanged)
    Q_PROPERTY(QVariantList projectChats READ projectChats NOTIFY chatsChanged)

    Q_PROPERTY(qint64 currentProjectId READ currentProjectId NOTIFY currentContextChanged)
    Q_PROPERTY(QString currentProjectName READ currentProjectName NOTIFY currentContextChanged)
    Q_PROPERTY(qint64 currentChatId READ currentChatId NOTIFY currentContextChanged)
    Q_PROPERTY(QString currentChatTitle READ currentChatTitle NOTIFY currentContextChanged)

    Q_PROPERTY(QString currentEffort READ currentEffort WRITE setCurrentEffort NOTIFY chatSettingsChanged)
    Q_PROPERTY(bool currentWebSearch READ currentWebSearch WRITE setCurrentWebSearch NOTIFY chatSettingsChanged)
    Q_PROPERTY(bool currentAgentMode READ currentAgentMode WRITE setCurrentAgentMode NOTIFY chatSettingsChanged)
    Q_PROPERTY(QString currentExecutionMode READ currentExecutionMode WRITE setCurrentExecutionMode NOTIFY chatSettingsChanged)
    Q_PROPERTY(bool currentArtifactsEnabled READ currentArtifactsEnabled WRITE setCurrentArtifactsEnabled NOTIFY chatSettingsChanged)
    Q_PROPERTY(bool currentMarkdownSummaryEnabled READ currentMarkdownSummaryEnabled WRITE setCurrentMarkdownSummaryEnabled NOTIFY chatSettingsChanged)
    Q_PROPERTY(QString currentWorkingDir READ currentWorkingDir NOTIFY currentContextChanged)
    Q_PROPERTY(int currentContextLimit READ currentContextLimit WRITE setCurrentContextLimit NOTIFY chatSettingsChanged)
    Q_PROPERTY(QString currentMemoryMode READ currentMemoryMode WRITE setCurrentMemoryMode NOTIFY chatSettingsChanged)

    // Context usage (exact server-calibrated + real-time streaming/draft estimates)
    Q_PROPERTY(int usedContextTokens READ usedContextTokens NOTIFY contextUsageChanged)
    Q_PROPERTY(int estimatedContextTokens READ usedContextTokens NOTIFY contextUsageChanged)
    Q_PROPERTY(int lastPromptTokens READ lastPromptTokens NOTIFY contextUsageChanged)
    Q_PROPERTY(int lastCompletionTokens READ lastCompletionTokens NOTIFY contextUsageChanged)
    Q_PROPERTY(bool contextUsageIsExact READ contextUsageIsExact NOTIFY contextUsageChanged)
    Q_PROPERTY(double contextFillRatio READ contextFillRatio NOTIFY contextUsageChanged)
    Q_PROPERTY(int compactTriggerTokens READ compactTriggerTokens NOTIFY contextUsageChanged)
    Q_PROPERTY(int hardContextLimit READ hardContextLimit NOTIFY contextUsageChanged)

    // Auto-Compact & Memory Checkpoint state
    Q_PROPERTY(bool isCompacting READ isCompacting NOTIFY compactionStateChanged)
    Q_PROPERTY(QString compactionStatusText READ compactionStatusText NOTIFY compactionStateChanged)
    Q_PROPERTY(int compactionCount READ compactionCount NOTIFY compactionStateChanged)
    Q_PROPERTY(QString turnPhase READ turnPhaseName NOTIFY turnPhaseChanged)

    Q_PROPERTY(bool isGenerating READ isGenerating NOTIFY generatingChanged)
    Q_PROPERTY(bool switchingToQwen READ switchingToQwen NOTIFY engineSwitchChanged)
    Q_PROPERTY(QString switchingTargetEngine READ switchingTargetEngine NOTIFY engineSwitchChanged)
    Q_PROPERTY(QString engineSwitchStatus READ engineSwitchStatus NOTIFY engineSwitchChanged)
    Q_PROPERTY(QString activeLlmEngine READ activeLlmEngine NOTIFY activeLlmEngineChanged)
    Q_PROPERTY(bool isGlimmerActive READ isGlimmerActive NOTIFY activeLlmEngineChanged)
    Q_PROPERTY(QStringList availableReasoningEfforts READ availableReasoningEfforts NOTIFY activeLlmEngineChanged)
    Q_PROPERTY(bool engineChoicePending READ engineChoicePending NOTIFY engineChoiceChanged)
    Q_PROPERTY(QString pendingChoiceText READ pendingChoiceText NOTIFY engineChoiceChanged)
    Q_PROPERTY(QVariantList pendingChoiceAttachments READ pendingChoiceAttachments NOTIFY engineChoiceChanged)
    Q_PROPERTY(double liveTokPerSec READ liveTokPerSec NOTIFY liveMetricsChanged)
    Q_PROPERTY(qint64 liveElapsedMs READ liveElapsedMs NOTIFY liveMetricsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    Q_PROPERTY(QString statusNotice READ statusNotice NOTIFY statusNoticeChanged)
    Q_PROPERTY(QString lastExportedFilePath READ lastExportedFilePath NOTIFY lastExportedChanged)
    Q_PROPERTY(qint64 titleGeneratingChatId READ titleGeneratingChatId NOTIFY titleGeneratingChanged)
    Q_PROPERTY(QString platformName READ platformName CONSTANT)

    // Agent circuit breaker pause state
    Q_PROPERTY(bool agentPaused READ agentPaused NOTIFY agentPauseChanged)
    Q_PROPERTY(QString agentPauseReason READ agentPauseReason NOTIFY agentPauseChanged)
    Q_PROPERTY(bool agentPauseCanContinue READ agentPauseCanContinue NOTIFY agentPauseChanged)
    Q_PROPERTY(int agentStepCount READ agentStepCount NOTIFY agentPauseChanged)

    // Per-chat queued messages ("Mensagens em espera")
    Q_PROPERTY(QVariantList queuedMessages READ queuedMessages NOTIFY queuedMessagesChanged)
    Q_PROPERTY(int queuedMessageCount READ queuedMessageCount NOTIFY queuedMessagesChanged)

public:
    explicit AppController(AppSettings* settings,
                           Database* db,
                           PlatformBridge* platform,
                           LlmClient* llm,
                           MessageModel* messageModel,
                           MemoryManager* memory,
                           AgentRunner* agent,
                           ArtifactManager* artifacts = nullptr,
                           ActivityTracker* activity = nullptr,
                           QObject* parent = nullptr);

    void setHubClient(HubClient* hub);
    void setServerManager(ServerManager* serverManager);
    void setSpeechController(QObject* speech);
    void setNativeFileDialog(QObject* dialog);
    bool switchingToQwen() const { return m_switchingToQwen; }
    QString switchingTargetEngine() const { return m_switchingTargetEngine; }
    QString engineSwitchStatus() const { return m_engineSwitchStatus; }
    QString activeLlmEngine() const { return m_activeLlmEngine; }
    bool isGlimmerActive() const { return m_activeLlmEngine == QStringLiteral("glimmer"); }
    QStringList availableReasoningEfforts() const;
    bool engineChoicePending() const { return m_engineChoicePending; }
    QString pendingChoiceText() const { return m_pendingChoiceText; }
    QVariantList pendingChoiceAttachments() const { return m_pendingChoiceAttachments; }
    QString lastExportedFilePath() const { return m_lastExportedFilePath; }

    static QString normalizeEffortForEngine(const QString& effort, const QString& engine);
    static QStringList reasoningEffortsForEngine(const QString& engine);

    QString buildSystemPrompt() const;

    QVariantList projects() const { return m_projects; }
    QVariantList standaloneChats() const { return m_standaloneChats; }
    QVariantList projectChats() const { return m_projectChats; }

    qint64 currentProjectId() const { return m_currentProjectId.value_or(0); }
    QString currentProjectName() const { return m_currentProjectName; }
    qint64 currentChatId() const { return m_currentChatId; }
    QString currentChatTitle() const { return m_currentChatTitle; }

    QString currentEffort() const { return m_currentEffort; }
    void setCurrentEffort(const QString& effort);

    bool currentWebSearch() const { return m_currentWebSearch; }
    void setCurrentWebSearch(bool enabled);

    bool currentAgentMode() const { return m_currentAgentMode; }
    void setCurrentAgentMode(bool enabled);

    QString currentExecutionMode() const { return m_currentExecutionMode; }
    void setCurrentExecutionMode(const QString& mode);

    bool currentArtifactsEnabled() const { return m_currentArtifactsEnabled; }
    void setCurrentArtifactsEnabled(bool enabled);

    bool currentMarkdownSummaryEnabled() const { return m_currentMarkdownSummaryEnabled; }
    void setCurrentMarkdownSummaryEnabled(bool enabled);

    QString currentWorkingDir() const { return m_currentWorkingDir; }

    int currentContextLimit() const { return m_currentContextLimit; }
    void setCurrentContextLimit(int limit);

    QString currentMemoryMode() const { return m_currentMemoryMode; }
    void setCurrentMemoryMode(const QString& mode);

    int usedContextTokens() const { return m_usedContextTokens; }
    int estimatedContextTokens() const { return m_usedContextTokens; }
    int lastPromptTokens() const { return m_lastPromptTokens; }
    int lastCompletionTokens() const { return m_lastCompletionTokens; }
    bool contextUsageIsExact() const { return m_contextUsageIsExact; }
    double contextFillRatio() const;
    int effectiveOutputReserve() const;
    int hardContextLimit() const;
    int compactTriggerTokens() const;

    bool isCompacting() const { return m_isCompacting; }
    QString compactionStatusText() const { return m_compactionStatusText; }
    int compactionCount() const { return m_compactionCount; }
    QString turnPhaseName() const;

    bool isGenerating() const { return m_isGenerating; }
    double liveTokPerSec() const { return m_liveTokPerSec; }
    qint64 liveElapsedMs() const { return m_liveElapsedMs; }
    QString lastError() const { return m_lastError; }
    QString statusNotice() const { return m_statusNotice; }
    qint64 titleGeneratingChatId() const { return m_titleGeneratingChatId; }
    QString platformName() const { return m_platform->platformName(); }

    bool agentPaused() const { return m_agentPaused; }
    QString agentPauseReason() const { return m_agentPauseReason; }
    bool agentPauseCanContinue() const { return m_agentPauseCanContinue; }
    int agentStepCount() const { return m_agentStepCount; }

    QVariantList queuedMessages() const;
    int queuedMessageCount() const;

    Q_INVOKABLE void reloadAll();
    Q_INVOKABLE void selectProject(qint64 projectId);
    Q_INVOKABLE void selectChat(qint64 chatId);
    Q_INVOKABLE void newChat(qint64 projectId = 0);
    Q_INVOKABLE void deleteChat(qint64 chatId);
    Q_INVOKABLE void renameChat(qint64 chatId, const QString& title);
    Q_INVOKABLE void toggleChatPin(qint64 chatId);
    Q_INVOKABLE bool moveChatToProject(const QString& chatId, const QString& targetProjectId);
    Q_INVOKABLE void regenerateChatTitleWithAi(qint64 chatId);
    Q_INVOKABLE void clearStatusNotice();

    Q_INVOKABLE qint64 createProject(const QString& name,
                                     const QString& description,
                                     const QString& workingDir,
                                     const QString& rulesFile,
                                     const QString& memoryMode,
                                     const QString& permissionMode,
                                     const QString& instructions = QString(),
                                     const QString& defaultExecutionMode = QString());
    Q_INVOKABLE void updateProject(qint64 id,
                                   const QString& name,
                                   const QString& description,
                                   const QString& workingDir,
                                   const QString& rulesFile,
                                   const QString& memoryMode,
                                   const QString& permissionMode,
                                   const QString& instructions = QStringLiteral("__KEEP__"),
                                   const QString& defaultExecutionMode = QStringLiteral("__KEEP__"));
    Q_INVOKABLE void updateProjectInstructions(qint64 id, const QString& instructions);
    Q_INVOKABLE bool addProjectContextFile(qint64 id, const QString& filePathOrUrl);
    Q_INVOKABLE bool removeProjectContextFile(qint64 id, const QString& filePath);
    Q_INVOKABLE void deleteProject(qint64 projectId);

    Q_INVOKABLE QVariantMap prepareAttachmentFromPath(const QString& filePathOrUrl);
    Q_INVOKABLE void prepareAttachmentsAsync(const QStringList& pathsOrUrls);
    Q_INVOKABLE QVariantMap toggleAttachmentMode(const QVariantMap& attachment);
    Q_INVOKABLE QVariantMap captureClipboardImage();
    Q_INVOKABLE void setPendingAttachmentsCount(int imageCount, int videoCount);
    Q_INVOKABLE void setPendingAttachments(const QVariantList& attachments);

    Q_INVOKABLE void sendUserMessage(const QString& text, const QVariantList& attachments = {});
    Q_INVOKABLE void confirmChatEngineChoice(const QString& engine, bool rememberAsDefault = false);
    Q_INVOKABLE void cancelChatEngineChoice();
    Q_INVOKABLE void startChatEngine(const QString& engine);
    Q_INVOKABLE qint64 enqueueMessage(const QString& text, const QVariantList& attachments = {});
    Q_INVOKABLE void forceSendMessage(const QString& text, const QVariantList& attachments = {});
    Q_INVOKABLE void forceSendQueuedMessage(qint64 queueId);
    Q_INVOKABLE void removeQueuedMessage(qint64 queueId);
    Q_INVOKABLE void updateQueuedMessage(qint64 queueId, const QString& newText);
    Q_INVOKABLE void clearQueuedMessages();
    Q_INVOKABLE void compactContextNow();
    Q_INVOKABLE void stopGeneration();
    Q_INVOKABLE void continueAgentSteps(int extraSteps = 15);
    Q_INVOKABLE void dismissAgentPause();
    Q_INVOKABLE void regenerateLast();
    Q_INVOKABLE void editAndResend(qint64 messageId, const QString& newText);
    Q_INVOKABLE qint64 branchChatFromMessage(qint64 messageId);
    Q_INVOKABLE void copyToClipboard(const QString& text);
    Q_INVOKABLE void copyPlainTextToClipboard(const QString& markdown);
    Q_INVOKABLE void copyRichHtmlToClipboard(const QString& markdown);
    Q_INVOKABLE QString exportMessageToDocument(qint64 messageId, const QString& format);
    Q_INVOKABLE QString exportMessageToPath(qint64 messageId, const QString& format, const QString& destPath);
    Q_INVOKABLE QString exportShareableCardHtml(qint64 messageId, const QString& explicitDestPath = QString());
    Q_INVOKABLE QString exportConversationUntilMessage(qint64 messageId, const QString& format, const QString& explicitDestPath = QString());
    Q_INVOKABLE void openLastExportedFile();
    Q_INVOKABLE void openLastExportedFolder();
    Q_INVOKABLE void clearLastExportedFile();
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void clearError();

    static QString stripMarkdownToPlainText(const QString& markdown);
    static QString markdownToRichHtml(const QString& markdown);

    // Flush any queued streaming deltas immediately (also useful in tests)
    void flushStreamingNow();
    void setCompactionSummaryTimeoutMs(int ms);
    void setTitleGenerationTimeoutMs(int ms);
    void setHubManagedPortForTest(int port) { m_hubManagedPort = port; }
    void setSwitchPollIntervalMsForTest(int ms) { m_qwenSwitchTimer.setInterval(qBound(10, ms, 5000)); }
    int64_t compactedBeforeMessageId() const { return m_compactedBeforeMessageId; }
    QString compactionSummary() const { return m_compactionSummary; }

signals:
    void projectsChanged();
    void chatsChanged();
    void currentContextChanged();
    void chatSettingsChanged();
    void contextUsageChanged();
    void compactionStateChanged();
    void turnPhaseChanged();
    void contextCompacted(int beforeTokens, int afterTokens, bool savedToMemory, bool forcedFallback);
    void generatingChanged();
    void liveMetricsChanged();
    void errorChanged();
    void statusNoticeChanged();
    void lastExportedChanged();
    void titleGeneratingChanged();
    void chatMoved(qint64 chatId, qint64 targetProjectId, const QString& targetName);
    void agentPauseChanged();
    void queuedMessagesChanged();
    void engineSwitchChanged();
    void activeLlmEngineChanged();
    void engineChoiceChanged();
    void restoreComposerDraftRequested(const QString& text, const QVariantList& attachments);
    void scrollToBottomRequested();
    void attachmentsPrepared(const QVariantList& attachments);

private:
    struct MessageSegment {
        QString type;       // "reasoning" | "text" | "tool"
        QString text;       // for "reasoning" | "text"
        QString toolCallId; // for "tool"
    };

    struct QueuedMessage {
        qint64 id = 0;
        QString text;
        QVariantList attachments;
        qint64 createdAtMs = 0;
    };

    enum class TurnPhase {
        Idle,
        Compacting,
        Streaming,
        ExecutingTools
    };

    enum class CompactionOrigin {
        Manual,
        PreUserSend,
        MidAgentStep
    };

    struct PendingContinuation {
        enum class Kind {
            None,
            ResumeUserTurn,
            ResumeAgentStep
        };
        Kind kind = Kind::None;
        int64_t chatId = 0;
        int64_t userMessageId = 0;
        int stepIndex = 0;
        uint64_t generation = 0;

        bool isActive() const { return kind != Kind::None; }
        void clear() { *this = PendingContinuation{}; }
    };

    void setTurnPhase(TurnPhase phase);
    void loadChatsForContext();
    void loadMessagesForCurrentChat();
    void startLlmTurn(int64_t pendingUserMessageId = 0);
    void dispatchLlmTurnAfterPreflight();
    void sendAgentFollowUp();
    QJsonArray buildApiMessages(bool forTokenEstimation = false, int64_t excludeFromMessageId = 0) const;
    bool shouldCompactBeforeSend(int nextPayloadTokens) const;
    void beginCompaction(CompactionOrigin origin, bool manual, int64_t pendingUserMessageId, uint64_t gen);
    void finalizeCompaction(CompactionOrigin origin,
                            bool manual,
                            bool forcedFallback,
                            int beforeTokens,
                            int64_t cutoffMessageId,
                            int64_t pendingUserMessageId,
                            uint64_t gen,
                            const QString& summary,
                            const QJsonArray& keptActiveTurnTail);
    void resumePendingContinuation(uint64_t gen);
    QString buildDeterministicCompactionSummary(const QVector<MessageRecord>& msgsToCompact,
                                                const QJsonArray& turnItemsToCompact) const;
    QJsonArray buildCompactionSummaryPrompt(CompactionOrigin origin,
                                            int64_t excludeFromMessageId) const;
    static QJsonArray sanitizeToolSequence(const QJsonArray& seq);
    static QString formatCompactTokenCount(int tokens);
    void recomputeContextEstimate(bool persistToDb = false);
    int estimateFullPayloadTokens() const;
    int estimateAttachmentListTokens(const QJsonArray& attachments) const;
    void calibrateFromServerUsage(int promptTokens, int completionTokens);
    void persistActiveChatSettings();
    void flushStreamingBuffers(bool emitScroll = true);
    void checkpointStreamingMessage();
    QString serializeActiveSegments() const;
    void hydrateActiveSegmentsFromJson(const QString& json);
    void closeOpenTextAndReasoningSegments();
    void pauseAgentTurn(const QString& reason, bool canContinue);
    void clearAgentPauseState();
    void syncActiveLlmEngine();
    bool needsChatEngineStart() const;
    QString resolveConfiguredChatEngine() const;
    void commitAndDispatchUserMessage(const QString& trimmed, const QVariantList& attachments, const QString& explicitSwitchEngine);
    void beginLlmEngineSwitch(const QString& targetEngine, int64_t pendingUserMessageId);
    void beginQwenAutoSwitch(int64_t pendingUserMessageId);
    void pollQwenSwitchReady();
    void cancelQwenAutoSwitch();
    bool checkStreamingRepetitionLoop();
    void scheduleDrainQueuedMessage();
    void drainNextQueuedMessage(int64_t expectedChatId);
    void setStatusNotice(const QString& text, int autoClearMs = 4500);
    void applyAutoChatTitle(int64_t chatId, const QString& title, bool markGenerated);
    void maybeScheduleAutoTitleAfterFirstTurn(int64_t chatId, const QString& assistantText);
    void requestAiTitleForChat(int64_t chatId,
                               const QString& userSnippet,
                               const QString& assistantSnippet,
                               bool userRequested);

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    PlatformBridge* m_platform = nullptr;
    LlmClient* m_llm = nullptr;
    MessageModel* m_messageModel = nullptr;
    MemoryManager* m_memory = nullptr;
    AgentRunner* m_agent = nullptr;
    ArtifactManager* m_artifacts = nullptr;
    ActivityTracker* m_activity = nullptr;
    HubClient* m_hub = nullptr;
    ServerManager* m_serverManager = nullptr;
    QObject* m_speech = nullptr;
    QObject* m_nativeDialog = nullptr;
    QString m_lastExportedFilePath;
    QTimer m_qwenSwitchTimer;
    bool m_switchingToQwen = false;
    QString m_switchingTargetEngine;
    QString m_engineSwitchStatus;
    int64_t m_pendingSwitchUserMsgId = 0;
    int m_qwenSwitchTicks = 0;
    bool m_switchModelsProbed = false;
    bool m_switchModelsReady = false;
    int m_hubManagedPort = 8080;
    QString m_activeLlmEngine;
    bool m_engineChoicePending = false;
    QString m_pendingChoiceText;
    QVariantList m_pendingChoiceAttachments;

    QVariantList m_projects;
    QVariantList m_standaloneChats;
    QVariantList m_projectChats;

    std::optional<int64_t> m_currentProjectId;
    QString m_currentProjectName;
    int64_t m_currentChatId = 0;
    QString m_currentChatTitle;

    QString m_currentEffort = QStringLiteral("high");
    bool m_currentWebSearch = false;
    bool m_currentAgentMode = false;
    QString m_currentExecutionMode = QStringLiteral("chat");
    bool m_currentArtifactsEnabled = true;
    bool m_currentMarkdownSummaryEnabled = false;
    int m_currentArtifactsOverride = -1;
    int m_currentMdSummaryOverride = -1;
    QString m_currentWorkingDir;
    int m_currentContextLimit = 262144;
    QString m_currentMemoryMode = QStringLiteral("global_only");

    // Real + live context tracking
    int m_usedContextTokens = 0;
    int m_lastPromptTokens = 0;
    int m_lastCompletionTokens = 0;
    int m_serverBaseContextTokens = 0;
    int m_unmeasuredDeltaTokens = 0;
    int m_turnBaseTokens = 0;
    int m_pendingAttachmentTokens = 0;
    qint64 m_streamedTurnChars = 0;
    bool m_contextUsageIsExact = false;

    // Auto-Compact & checkpoint state
    int64_t m_compactedBeforeMessageId = 0;
    QString m_compactionSummary;
    int m_compactionCount = 0;
    bool m_isCompacting = false;
    QString m_compactionStatusText;
    int m_compactionSummaryTimeoutMs = 35000;
    bool m_midTurnCompactedSinceLastStep = false;
    int m_hardCapPayloadTokens = 0;
    TurnPhase m_turnPhase = TurnPhase::Idle;
    PendingContinuation m_pendingContinuation;
    uint64_t m_compactionGeneration = 0;

    bool m_isGenerating = false;
    std::atomic<bool> m_stopRequested{false};
    int m_streamingRow = -1;
    int m_agentStepCount = 0;
    int m_currentTurnStepLimit = 25;
    QJsonArray m_activeTurnConversation; // tracks assistant tool_calls + tool results within one user turn
    QString m_turnArtifactNotices;
    bool m_turnMdSummaryUpdated = false;
    bool m_mdSummaryToggledDuringTurn = false;
    bool m_turnMdSummaryAtDispatch = false;
    QVector<ToolCallState> m_accumulatedToolStates;
    QVector<QPair<QString, QString>> m_accumulatedSources;
    QVector<MessageSegment> m_activeSegments;
    int m_openReasoningSegmentIdx = -1;
    int m_openTextSegmentIdx = -1;
    bool m_needContentStepBreak = false;
    bool m_needReasoningStepBreak = false;

    // Stuck-loop & truncation circuit breaker
    QString m_lastErrorToolSignature;
    int m_consecutiveIdenticalErrors = 0;
    QString m_lastToolCallSignature;
    int m_consecutiveIdenticalCalls = 0;
    QString m_lastStepContent;
    QString m_lastStepReasoning;
    int m_consecutiveRepetitiveSteps = 0;
    int m_lastRepetitionCheckChars = 0;

    // Per-chat queued messages ("Mensagens em espera")
    QHash<int64_t, QVector<QueuedMessage>> m_queuedByChat;
    qint64 m_nextQueueId = 1;

    // Pause / resume state
    bool m_agentPaused = false;
    bool m_agentPauseCanContinue = false;
    QString m_agentPauseReason;
    int m_pausedStreamingRow = -1;
    int64_t m_pausedChatId = 0;
    bool m_pausedFromLength = false;
    bool m_pausedFromLoop = false;
    QString m_pausedPartialContent;

    // Streaming coalescing (~22 Hz = 45ms) & SQLite incremental checkpoint (2s)
    QTimer m_streamFlushTimer;
    QTimer m_dbCheckpointTimer;
    QString m_pendingReasoningDelta;
    QString m_pendingContentDelta;
    double m_pendingLiveTps = 0.0;
    qint64 m_pendingLiveElapsedMs = 0;
    bool m_metricsDirty = false;
    bool m_checkpointDirty = false;

    double m_liveTokPerSec = 0.0;
    qint64 m_liveElapsedMs = 0;
    QString m_lastError;
    QString m_statusNotice;
    QTimer m_statusNoticeTimer;
    ChatTitleGenerator* m_titleGenerator = nullptr;
    qint64 m_titleGeneratingChatId = 0;
    QSet<int64_t> m_autoTitleAttemptedChats;
};

} // namespace dfdx
