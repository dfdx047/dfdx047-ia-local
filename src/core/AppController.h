#pragma once

#include "agent/AgentRunner.h"
#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"
#include "core/MessageModel.h"
#include "network/LlmClient.h"
#include "platform/PlatformBridge.h"

#include <QJsonArray>
#include <QObject>
#include <QVariantList>

namespace dfdx {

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
    Q_PROPERTY(int currentContextLimit READ currentContextLimit WRITE setCurrentContextLimit NOTIFY chatSettingsChanged)
    Q_PROPERTY(QString currentMemoryMode READ currentMemoryMode WRITE setCurrentMemoryMode NOTIFY chatSettingsChanged)
    Q_PROPERTY(int estimatedContextTokens READ estimatedContextTokens NOTIFY contextUsageChanged)

    Q_PROPERTY(bool isGenerating READ isGenerating NOTIFY generatingChanged)
    Q_PROPERTY(double liveTokPerSec READ liveTokPerSec NOTIFY liveMetricsChanged)
    Q_PROPERTY(qint64 liveElapsedMs READ liveElapsedMs NOTIFY liveMetricsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    Q_PROPERTY(QString platformName READ platformName CONSTANT)

public:
    explicit AppController(AppSettings* settings,
                           Database* db,
                           PlatformBridge* platform,
                           LlmClient* llm,
                           MessageModel* messageModel,
                           MemoryManager* memory,
                           AgentRunner* agent,
                           QObject* parent = nullptr);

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

    int currentContextLimit() const { return m_currentContextLimit; }
    void setCurrentContextLimit(int limit);

    QString currentMemoryMode() const { return m_currentMemoryMode; }
    void setCurrentMemoryMode(const QString& mode);

    int estimatedContextTokens() const { return m_estimatedContextTokens; }

    bool isGenerating() const { return m_isGenerating; }
    double liveTokPerSec() const { return m_liveTokPerSec; }
    qint64 liveElapsedMs() const { return m_liveElapsedMs; }
    QString lastError() const { return m_lastError; }
    QString platformName() const { return m_platform->platformName(); }

    Q_INVOKABLE void reloadAll();
    Q_INVOKABLE void selectProject(qint64 projectId);
    Q_INVOKABLE void selectChat(qint64 chatId);
    Q_INVOKABLE void newChat(qint64 projectId = 0);
    Q_INVOKABLE void deleteChat(qint64 chatId);
    Q_INVOKABLE void renameChat(qint64 chatId, const QString& title);
    Q_INVOKABLE void toggleChatPin(qint64 chatId);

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
    Q_INVOKABLE QVariantMap captureClipboardImage();

    Q_INVOKABLE void sendUserMessage(const QString& text, const QVariantList& attachments = {});
    Q_INVOKABLE void stopGeneration();
    Q_INVOKABLE void regenerateLast();
    Q_INVOKABLE void editAndResend(qint64 messageId, const QString& newText);
    Q_INVOKABLE void copyToClipboard(const QString& text);
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void clearError();

signals:
    void projectsChanged();
    void chatsChanged();
    void currentContextChanged();
    void chatSettingsChanged();
    void contextUsageChanged();
    void generatingChanged();
    void liveMetricsChanged();
    void errorChanged();
    void scrollToBottomRequested();

private:
    void loadChatsForContext();
    void loadMessagesForCurrentChat();
    void startLlmTurn();
    void sendAgentFollowUp();
    QJsonArray buildApiMessages() const;
    void recomputeContextEstimate();
    void persistActiveChatSettings();

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    PlatformBridge* m_platform = nullptr;
    LlmClient* m_llm = nullptr;
    MessageModel* m_messageModel = nullptr;
    MemoryManager* m_memory = nullptr;
    AgentRunner* m_agent = nullptr;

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
    int m_currentContextLimit = 262144;
    QString m_currentMemoryMode = QStringLiteral("global_only");
    int m_estimatedContextTokens = 0;

    bool m_isGenerating = false;
    int m_streamingRow = -1;
    int m_agentStepCount = 0;
    QJsonArray m_activeTurnConversation; // tracks assistant tool_calls + tool results within one user turn
    QVector<ToolCallState> m_accumulatedToolStates;
    QVector<QPair<QString, QString>> m_accumulatedSources;

    double m_liveTokPerSec = 0.0;
    qint64 m_liveElapsedMs = 0;
    QString m_lastError;
};

} // namespace dfdx
