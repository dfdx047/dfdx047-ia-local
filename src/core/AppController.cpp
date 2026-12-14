#include "core/AppController.h"
#include "agent/ToolRegistry.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QVariantMap>

namespace dfdx {

namespace {
QString humanSizeStr(qint64 bytes)
{
    if (bytes >= 1024 * 1024) return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    if (bytes >= 1024) return QStringLiteral("%1 KB").arg(bytes / 1024);
    return QStringLiteral("%1 B").arg(bytes);
}
} // namespace

AppController::AppController(AppSettings* settings,
                             Database* db,
                             PlatformBridge* platform,
                             LlmClient* llm,
                             MessageModel* messageModel,
                             MemoryManager* memory,
                             AgentRunner* agent,
                             QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
    , m_platform(platform)
    , m_llm(llm)
    , m_messageModel(messageModel)
    , m_memory(memory)
    , m_agent(agent)
{
    m_currentEffort = m_settings->defaultEffort();
    m_currentContextLimit = m_settings->defaultContextLimit();
    m_currentExecutionMode = m_settings->defaultExecutionMode();
    m_currentWebSearch = m_settings->defaultWebSearch();
    m_currentAgentMode = (m_currentExecutionMode == QStringLiteral("agent") || m_currentExecutionMode == QStringLiteral("plan"));

    connect(m_llm, &LlmClient::reasoningDelta, this, [this](const QString& text) {
        if (m_streamingRow >= 0) {
            m_messageModel->appendReasoningDelta(m_streamingRow, text);
            emit scrollToBottomRequested();
        }
    });

    connect(m_llm, &LlmClient::contentDelta, this, [this](const QString& text) {
        if (m_streamingRow >= 0) {
            m_messageModel->appendContentDelta(m_streamingRow, text);
            emit scrollToBottomRequested();
        }
    });

    connect(m_llm, &LlmClient::streamMetrics, this, [this](double tps, qint64 elapsedMs, int) {
        m_liveTokPerSec = tps;
        m_liveElapsedMs = elapsedMs;
        emit liveMetricsChanged();
    });

    connect(m_llm, &LlmClient::streamFinished, this, [this](const SseResult& res, double tps, qint64 elapsedMs) {
        if (m_streamingRow < 0) return;

        if (!res.toolCalls.isEmpty() && res.finishReason != QStringLiteral("aborted")) {
            ++m_agentStepCount;

            // Append assistant tool_calls message to ephemeral turn conversation
            QJsonArray tcJson;
            for (const auto& tc : res.toolCalls) {
                QJsonObject fn{{QStringLiteral("name"), tc.name},
                               {QStringLiteral("arguments"), tc.arguments}};
                tcJson.append(QJsonObject{{QStringLiteral("id"), tc.id.isEmpty() ? QStringLiteral("call_%1").arg(tc.index) : tc.id},
                                          {QStringLiteral("type"), QStringLiteral("function")},
                                          {QStringLiteral("function"), fn}});
            }
            QJsonObject asstMsg;
            asstMsg.insert(QStringLiteral("role"), QStringLiteral("assistant"));
            asstMsg.insert(QStringLiteral("content"), res.content);
            if (!res.reasoning.isEmpty()) asstMsg.insert(QStringLiteral("reasoning_content"), res.reasoning);
            asstMsg.insert(QStringLiteral("tool_calls"), tcJson);
            m_activeTurnConversation.append(asstMsg);

            AgentRunner::Context ctx;
            ctx.projectId = m_currentProjectId;
            ctx.memoryMode = memoryModeFromString(m_currentMemoryMode);
            ctx.executionMode = m_currentExecutionMode;
            if (m_currentProjectId.has_value()) {
                const auto pOpt = m_db->getProject(*m_currentProjectId);
                if (pOpt.has_value()) {
                    ctx.workingDir = pOpt->workingDir;
                    ctx.permissionMode = pOpt->permissionMode;
                }
            }

            const int baseOffset = m_accumulatedToolStates.size();
            m_agent->startBatch(
                res.toolCalls,
                ctx,
                [this, baseOffset](const QVector<ToolCallState>& batchStates, const QVector<QPair<QString, QString>>& batchSources) {
                    if (m_streamingRow < 0) return;
                    QVector<ToolCallState> combined = m_accumulatedToolStates.mid(0, baseOffset);
                    combined.append(batchStates);
                    m_accumulatedToolStates = combined;

                    QJsonArray srcArr;
                    for (const auto& sp : m_accumulatedSources) {
                        srcArr.append(QJsonObject{{QStringLiteral("title"), sp.first}, {QStringLiteral("url"), sp.second}});
                    }
                    for (const auto& sp : batchSources) {
                        srcArr.append(QJsonObject{{QStringLiteral("title"), sp.first}, {QStringLiteral("url"), sp.second}});
                    }

                    m_messageModel->setToolCallsJson(m_streamingRow, QString::fromUtf8(QJsonDocument(ToolRegistry::toJsonArray(m_accumulatedToolStates)).toJson(QJsonDocument::Compact)));
                    m_messageModel->setSourcesJson(m_streamingRow, QString::fromUtf8(QJsonDocument(srcArr).toJson(QJsonDocument::Compact)));
                    emit scrollToBottomRequested();
                },
                [this](const QJsonArray& toolResultMessages) {
                    if (m_streamingRow < 0) return;
                    for (const auto& tm : toolResultMessages) {
                        m_activeTurnConversation.append(tm);
                    }
                    // Capture sources permanently into m_accumulatedSources
                    const auto curSrcArr = QJsonDocument::fromJson(m_messageModel->recordAt(m_streamingRow).sourcesJson.toUtf8()).array();
                    m_accumulatedSources.clear();
                    for (const auto& item : curSrcArr) {
                        const auto o = item.toObject();
                        m_accumulatedSources.append({o.value(QStringLiteral("title")).toString(), o.value(QStringLiteral("url")).toString()});
                    }
                    sendAgentFollowUp();
                });
            return;
        }

        // Finalize assistant message in DB & model
        MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
        rec.promptTokens = res.promptTokens;
        rec.completionTokens = res.completionTokens;
        rec.tokPerSec = tps;
        rec.elapsedMs = elapsedMs;
        m_db->updateMessage(rec);
        m_messageModel->finishStreaming(m_streamingRow, res.promptTokens, res.completionTokens, tps, elapsedMs);

        m_streamingRow = -1;
        m_isGenerating = false;
        m_liveTokPerSec = tps;
        m_liveElapsedMs = elapsedMs;
        emit liveMetricsChanged();
        emit generatingChanged();
        recomputeContextEstimate();
    });

    connect(m_llm, &LlmClient::streamError, this, [this](const QString& msg) {
        m_lastError = msg;
        emit errorChanged();
        if (m_streamingRow >= 0) {
            MessageRecord rec = m_messageModel->recordAt(m_streamingRow);
            if (rec.content.isEmpty()) {
                rec.content = QStringLiteral("[Erro: %1]").arg(msg);
                m_db->updateMessage(rec);
                m_messageModel->updateMessageRecord(m_streamingRow, rec);
            }
            m_messageModel->finishStreaming(m_streamingRow, 0, 0, 0.0, m_liveElapsedMs);
        }
        m_streamingRow = -1;
        m_isGenerating = false;
        emit generatingChanged();
    });

    reloadAll();
}

void AppController::reloadAll()
{
    m_projects.clear();
    const auto projList = m_db->listProjects();
    for (const auto& p : projList) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), static_cast<qint64>(p.id));
        map.insert(QStringLiteral("name"), p.name);
        map.insert(QStringLiteral("description"), p.description);
        map.insert(QStringLiteral("workingDir"), p.workingDir);
        map.insert(QStringLiteral("rulesFile"), p.rulesFile);
        map.insert(QStringLiteral("instructions"), p.instructions);
        map.insert(QStringLiteral("contextFiles"), QJsonDocument::fromJson(p.contextFilesJson.toUtf8()).array().toVariantList());
        map.insert(QStringLiteral("defaultExecutionMode"), p.defaultExecutionMode);
        map.insert(QStringLiteral("memoryMode"), memoryModeToString(p.memoryMode));
        map.insert(QStringLiteral("permissionMode"), permissionModeToString(p.permissionMode));
        m_projects.append(map);
    }
    emit projectsChanged();

    loadChatsForContext();

    if (m_currentChatId == 0) {
        if (!m_standaloneChats.isEmpty()) {
            selectChat(m_standaloneChats.first().toMap().value(QStringLiteral("id")).toLongLong());
        } else {
            newChat(0);
        }
    }
}

void AppController::loadChatsForContext()
{
    m_standaloneChats.clear();
    for (const auto& c : m_db->listChats(std::nullopt, true)) {
        m_standaloneChats.append(QVariantMap{
            {QStringLiteral("id"), static_cast<qint64>(c.id)},
            {QStringLiteral("title"), c.title},
            {QStringLiteral("pinned"), c.pinned},
            {QStringLiteral("updatedAt"), c.updatedAt}
        });
    }

    m_projectChats.clear();
    if (m_currentProjectId.has_value()) {
        for (const auto& c : m_db->listChats(m_currentProjectId, false)) {
            m_projectChats.append(QVariantMap{
                {QStringLiteral("id"), static_cast<qint64>(c.id)},
                {QStringLiteral("title"), c.title},
                {QStringLiteral("pinned"), c.pinned},
                {QStringLiteral("updatedAt"), c.updatedAt}
            });
        }
    }
    emit chatsChanged();
}

void AppController::selectProject(qint64 projectId)
{
    if (projectId <= 0) {
        m_currentProjectId.reset();
        m_currentProjectName.clear();
        loadChatsForContext();
        emit currentContextChanged();
        if (!m_standaloneChats.isEmpty()) {
            selectChat(m_standaloneChats.first().toMap().value(QStringLiteral("id")).toLongLong());
        } else {
            newChat(0);
        }
        return;
    }

    const auto projOpt = m_db->getProject(projectId);
    if (!projOpt.has_value()) return;
    m_currentProjectId = projOpt->id;
    m_currentProjectName = projOpt->name;
    loadChatsForContext();
    emit currentContextChanged();

    if (!m_projectChats.isEmpty()) {
        selectChat(m_projectChats.first().toMap().value(QStringLiteral("id")).toLongLong());
    } else {
        newChat(projOpt->id);
    }
}

void AppController::selectChat(qint64 chatId)
{
    if (m_isGenerating) stopGeneration();
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;

    m_currentChatId = chatOpt->id;
    m_currentChatTitle = chatOpt->title;
    m_currentEffort = chatOpt->reasoningEffort;
    m_currentWebSearch = chatOpt->webSearchEnabled;
    if (!chatOpt->executionMode.isEmpty()) {
        m_currentExecutionMode = chatOpt->executionMode;
    } else {
        m_currentExecutionMode = chatOpt->agentModeEnabled ? QStringLiteral("agent") : QStringLiteral("chat");
    }
    m_currentAgentMode = (m_currentExecutionMode == QStringLiteral("agent") || m_currentExecutionMode == QStringLiteral("plan"));
    m_currentContextLimit = chatOpt->contextLimit;

    if (chatOpt->projectId.has_value()) {
        const auto pOpt = m_db->getProject(*chatOpt->projectId);
        m_currentProjectId = chatOpt->projectId;
        m_currentProjectName = pOpt ? pOpt->name : QString();
        m_currentMemoryMode = !chatOpt->memoryModeOverride.isEmpty()
            ? chatOpt->memoryModeOverride
            : (pOpt ? memoryModeToString(pOpt->memoryMode) : QStringLiteral("project_only"));
    } else {
        m_currentProjectId.reset();
        m_currentProjectName.clear();
        m_currentMemoryMode = !chatOpt->memoryModeOverride.isEmpty()
            ? chatOpt->memoryModeOverride
            : QStringLiteral("global_only");
    }

    loadChatsForContext();
    loadMessagesForCurrentChat();
    emit currentContextChanged();
    emit chatSettingsChanged();
}

void AppController::newChat(qint64 projectId)
{
    if (m_isGenerating) stopGeneration();

    ChatRecord c;
    QString projExecMode;
    if (projectId > 0) {
        c.projectId = projectId;
        const auto pOpt = m_db->getProject(projectId);
        c.title = pOpt ? QStringLiteral("Chat em %1").arg(pOpt->name) : QStringLiteral("Novo Chat");
        if (pOpt && !pOpt->defaultExecutionMode.isEmpty()) {
            projExecMode = pOpt->defaultExecutionMode;
        }
    } else {
        c.title = QStringLiteral("Novo Chat");
    }
    c.reasoningEffort = m_settings->defaultEffort();
    c.webSearchEnabled = m_settings->defaultWebSearch();
    c.executionMode = projExecMode.isEmpty() ? m_settings->defaultExecutionMode() : projExecMode;
    c.agentModeEnabled = (c.executionMode == QStringLiteral("agent") || c.executionMode == QStringLiteral("plan"));
    c.contextLimit = m_settings->defaultContextLimit();
    const int64_t newId = m_db->createChat(c);
    if (newId > 0) {
        loadChatsForContext();
        selectChat(newId);
    }
}

void AppController::deleteChat(qint64 chatId)
{
    if (chatId <= 0) return;
    const bool deletingCurrent = (chatId == m_currentChatId);
    m_db->deleteChat(chatId);
    loadChatsForContext();
    if (deletingCurrent) {
        m_currentChatId = 0;
        const auto& list = m_currentProjectId.has_value() ? m_projectChats : m_standaloneChats;
        if (!list.isEmpty()) {
            selectChat(list.first().toMap().value(QStringLiteral("id")).toLongLong());
        } else {
            newChat(m_currentProjectId.value_or(0));
        }
    }
}

void AppController::renameChat(qint64 chatId, const QString& title)
{
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;
    ChatRecord updated = *chatOpt;
    updated.title = title.trimmed();
    if (updated.title.isEmpty()) return;
    m_db->updateChat(updated);
    if (chatId == m_currentChatId) {
        m_currentChatTitle = updated.title;
        emit currentContextChanged();
    }
    loadChatsForContext();
}

void AppController::toggleChatPin(qint64 chatId)
{
    const auto chatOpt = m_db->getChat(chatId);
    if (!chatOpt.has_value()) return;
    ChatRecord updated = *chatOpt;
    updated.pinned = !updated.pinned;
    m_db->updateChat(updated);
    loadChatsForContext();
}

qint64 AppController::createProject(const QString& name,
                                    const QString& description,
                                    const QString& workingDir,
                                    const QString& rulesFile,
                                    const QString& memoryMode,
                                    const QString& permissionMode,
                                    const QString& instructions,
                                    const QString& defaultExecutionMode)
{
    ProjectRecord p;
    p.name = name.trimmed().isEmpty() ? QStringLiteral("Projeto") : name.trimmed();
    p.description = description;
    p.workingDir = workingDir.trimmed();
    p.rulesFile = rulesFile.trimmed();
    p.instructions = instructions;
    p.contextFilesJson = QStringLiteral("[]");
    const QString normExec = defaultExecutionMode.trimmed().toLower();
    if (normExec == QStringLiteral("chat") || normExec == QStringLiteral("plan") || normExec == QStringLiteral("agent")) {
        p.defaultExecutionMode = normExec;
    }
    p.memoryMode = memoryModeFromString(memoryMode, MemoryMode::ProjectOnly);
    p.permissionMode = permissionModeFromString(permissionMode);
    const int64_t id = m_db->createProject(p);
    reloadAll();
    if (id > 0) selectProject(id);
    return id;
}

void AppController::updateProject(qint64 id,
                                  const QString& name,
                                  const QString& description,
                                  const QString& workingDir,
                                  const QString& rulesFile,
                                  const QString& memoryMode,
                                  const QString& permissionMode,
                                  const QString& instructions,
                                  const QString& defaultExecutionMode)
{
    const auto existingOpt = m_db->getProject(id);
    ProjectRecord p = existingOpt.value_or(ProjectRecord{});
    p.id = id;
    p.name = name.trimmed().isEmpty() ? p.name : name.trimmed();
    p.description = description;
    p.workingDir = workingDir.trimmed();
    p.rulesFile = rulesFile.trimmed();
    if (instructions != QStringLiteral("__KEEP__")) {
        p.instructions = instructions;
    }
    if (defaultExecutionMode != QStringLiteral("__KEEP__")) {
        const QString normExec = defaultExecutionMode.trimmed().toLower();
        if (normExec == QStringLiteral("chat") || normExec == QStringLiteral("plan") || normExec == QStringLiteral("agent")) {
            p.defaultExecutionMode = normExec;
        } else {
            p.defaultExecutionMode.clear();
        }
    }
    p.memoryMode = memoryModeFromString(memoryMode, MemoryMode::ProjectOnly);
    p.permissionMode = permissionModeFromString(permissionMode);
    m_db->updateProject(p);
    reloadAll();
    if (m_currentProjectId == id) {
        m_currentProjectName = p.name;
        emit currentContextChanged();
    }
}

void AppController::updateProjectInstructions(qint64 id, const QString& instructions)
{
    auto pOpt = m_db->getProject(id);
    if (!pOpt.has_value()) return;
    pOpt->instructions = instructions;
    m_db->updateProject(*pOpt);
    reloadAll();
}

bool AppController::addProjectContextFile(qint64 id, const QString& filePathOrUrl)
{
    auto pOpt = m_db->getProject(id);
    if (!pOpt.has_value()) return false;

    QString path = filePathOrUrl.trimmed();
    const QUrl url(path);
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return false;

    QJsonArray arr = QJsonDocument::fromJson(pOpt->contextFilesJson.toUtf8()).array();
    const QString absPath = fi.absoluteFilePath();
    for (const auto& item : arr) {
        if (item.toObject().value(QStringLiteral("path")).toString() == absPath) {
            return true; // already attached
        }
    }
    arr.append(QJsonObject{
        {QStringLiteral("path"), absPath},
        {QStringLiteral("name"), fi.fileName()},
        {QStringLiteral("sizeBytes"), fi.size()},
        {QStringLiteral("sizeText"), humanSizeStr(fi.size())}
    });
    pOpt->contextFilesJson = QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    if (!m_db->updateProject(*pOpt)) return false;
    reloadAll();
    return true;
}

bool AppController::removeProjectContextFile(qint64 id, const QString& filePath)
{
    auto pOpt = m_db->getProject(id);
    if (!pOpt.has_value()) return false;

    const QJsonArray arr = QJsonDocument::fromJson(pOpt->contextFilesJson.toUtf8()).array();
    QJsonArray next;
    bool removed = false;
    for (const auto& item : arr) {
        if (item.toObject().value(QStringLiteral("path")).toString() == filePath) {
            removed = true;
            continue;
        }
        next.append(item);
    }
    if (!removed) return false;
    pOpt->contextFilesJson = QString::fromUtf8(QJsonDocument(next).toJson(QJsonDocument::Compact));
    if (!m_db->updateProject(*pOpt)) return false;
    reloadAll();
    return true;
}

void AppController::deleteProject(qint64 projectId)
{
    if (projectId <= 0) return;
    const bool wasCurrent = (m_currentProjectId == projectId);
    m_db->deleteProject(projectId);
    if (wasCurrent) {
        m_currentProjectId.reset();
        m_currentProjectName.clear();
        m_currentChatId = 0;
    }
    reloadAll();
}

QVariantMap AppController::prepareAttachmentFromPath(const QString& filePathOrUrl)
{
    QString path = filePathOrUrl.trimmed();
    const QUrl url(path);
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return {};

    const QString ext = fi.suffix().toLower();
    QString kind;
    if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg") || ext == QStringLiteral("webp")) {
        kind = QStringLiteral("image");
    } else if (ext == QStringLiteral("mp4") || ext == QStringLiteral("mkv") || ext == QStringLiteral("webm")) {
        kind = QStringLiteral("video");
    } else {
        return {};
    }

    return QVariantMap{
        {QStringLiteral("kind"), kind},
        {QStringLiteral("path"), fi.absoluteFilePath()},
        {QStringLiteral("name"), fi.fileName()},
        {QStringLiteral("sizeBytes"), fi.size()},
        {QStringLiteral("sizeText"), humanSizeStr(fi.size())}
    };
}

QVariantMap AppController::captureClipboardImage()
{
    const auto* cb = QGuiApplication::clipboard();
    if (!cb) return {};
    const QImage img = cb->image();
    if (img.isNull()) return {};

    QDir().mkpath(m_settings->attachmentsCacheDir());
    const QString outPath = m_settings->attachmentsCacheDir()
                            + QStringLiteral("/clip_%1.png").arg(QDateTime::currentMSecsSinceEpoch());
    if (!img.save(outPath, "PNG")) return {};

    const QFileInfo fi(outPath);
    return QVariantMap{
        {QStringLiteral("kind"), QStringLiteral("image")},
        {QStringLiteral("path"), fi.absoluteFilePath()},
        {QStringLiteral("name"), fi.fileName()},
        {QStringLiteral("sizeBytes"), fi.size()},
        {QStringLiteral("sizeText"), humanSizeStr(fi.size())}
    };
}

void AppController::loadMessagesForCurrentChat()
{
    if (m_currentChatId <= 0) {
        m_messageModel->clear();
        recomputeContextEstimate();
        return;
    }
    m_messageModel->setMessages(m_db->listMessages(m_currentChatId));
    recomputeContextEstimate();
    emit scrollToBottomRequested();
}

void AppController::persistActiveChatSettings()
{
    if (m_currentChatId <= 0) return;
    auto chatOpt = m_db->getChat(m_currentChatId);
    if (!chatOpt.has_value()) return;
    ChatRecord c = *chatOpt;
    c.reasoningEffort = m_currentEffort;
    c.webSearchEnabled = m_currentWebSearch;
    c.agentModeEnabled = m_currentAgentMode;
    c.executionMode = m_currentExecutionMode;
    c.contextLimit = m_currentContextLimit;
    c.memoryModeOverride = m_currentMemoryMode;
    m_db->updateChat(c);
}

void AppController::setCurrentEffort(const QString& effort)
{
    if (m_currentEffort == effort) return;
    m_currentEffort = effort;
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentWebSearch(bool enabled)
{
    if (m_currentWebSearch == enabled) return;
    m_currentWebSearch = enabled;
    m_settings->setDefaultWebSearch(enabled);
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentAgentMode(bool enabled)
{
    setCurrentExecutionMode(enabled ? QStringLiteral("agent") : QStringLiteral("chat"));
}

void AppController::setCurrentExecutionMode(const QString& mode)
{
    QString norm = mode.trimmed().toLower();
    if (norm != QStringLiteral("plan") && norm != QStringLiteral("agent")) {
        norm = QStringLiteral("chat");
    }
    const bool agentOn = (norm == QStringLiteral("agent") || norm == QStringLiteral("plan"));
    if (m_currentExecutionMode == norm && m_currentAgentMode == agentOn) return;
    m_currentExecutionMode = norm;
    m_currentAgentMode = agentOn;
    m_settings->setDefaultExecutionMode(norm);
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentContextLimit(int limit)
{
    if (m_currentContextLimit == limit) return;
    m_currentContextLimit = qBound(4096, limit, 262144);
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::setCurrentMemoryMode(const QString& mode)
{
    if (m_currentMemoryMode == mode) return;
    m_currentMemoryMode = mode;
    persistActiveChatSettings();
    emit chatSettingsChanged();
}

void AppController::sendUserMessage(const QString& text, const QVariantList& attachments)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() && attachments.isEmpty()) return;
    if (m_isGenerating) return;
    if (m_currentChatId <= 0) newChat(m_currentProjectId.value_or(0));

    QJsonArray attArr;
    for (const auto& item : attachments) {
        attArr.append(QJsonObject::fromVariantMap(item.toMap()));
    }

    MessageRecord userMsg;
    userMsg.chatId = m_currentChatId;
    userMsg.role = QStringLiteral("user");
    userMsg.content = trimmed;
    userMsg.attachmentsJson = QString::fromUtf8(QJsonDocument(attArr).toJson(QJsonDocument::Compact));
    userMsg.id = m_db->insertMessage(userMsg);
    m_messageModel->appendMessage(userMsg, false);

    if (m_messageModel->rowCount() == 1 && (m_currentChatTitle == QStringLiteral("Novo Chat") || m_currentChatTitle.startsWith(QStringLiteral("Chat em ")))) {
        QString autoTitle = trimmed.isEmpty() ? QStringLiteral("Mídia anexada") : trimmed.left(42).simplified();
        if (trimmed.length() > 42) autoTitle += QStringLiteral("...");
        renameChat(m_currentChatId, autoTitle);
    }

    startLlmTurn();
}

void AppController::startLlmTurn()
{
    clearError();
    MessageRecord assistantMsg;
    assistantMsg.chatId = m_currentChatId;
    assistantMsg.role = QStringLiteral("assistant");
    assistantMsg.id = m_db->insertMessage(assistantMsg);
    m_streamingRow = m_messageModel->appendMessage(assistantMsg, true);

    m_agentStepCount = 0;
    m_activeTurnConversation = QJsonArray();
    m_accumulatedToolStates.clear();
    m_accumulatedSources.clear();

    m_isGenerating = true;
    m_liveTokPerSec = 0.0;
    m_liveElapsedMs = 0;
    emit generatingChanged();
    emit liveMetricsChanged();
    emit scrollToBottomRequested();

    sendAgentFollowUp();
}

void AppController::sendAgentFollowUp()
{
    QJsonArray messages = buildApiMessages();
    for (const auto& extra : m_activeTurnConversation) {
        messages.append(extra);
    }

    const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
    ChatRequestOptions opts;
    opts.reasoningEffort = m_currentEffort;
    opts.temperature = m_settings->temperature();
    opts.topP = m_settings->topP();
    opts.topK = m_settings->topK();
    opts.maxTokens = m_settings->maxTokens();
    opts.contextLimit = m_currentContextLimit;
    opts.tools = ToolRegistry::schemasFor(m_currentAgentMode, m_currentWebSearch, memMode != MemoryMode::Off);

    m_llm->sendChatCompletion(messages, opts);
}

QJsonArray AppController::buildApiMessages() const
{
    QJsonArray arr;

    // Lean system prompt tuned for Qwen4-35B-A3B
    QString sysPrompt = QStringLiteral(
        "Você é o assistente DFDX047 rodando localmente (CachyOS Linux / Basalt-Ada Qwen4-35B-A3B). "
        "Seja direto, preciso e honesto; responda no idioma do usuário (português por padrão).");

    if (m_currentExecutionMode == QStringLiteral("plan")) {
        sysPrompt += QStringLiteral(
            " [MODO PLANO]: Primeiro investigue com ferramentas de leitura (read_file/list_dir/search_text), apresente um plano claro e objetivo ao usuário e peça confirmação antes de editar arquivos ou executar comandos no shell.");
    } else if (m_currentExecutionMode == QStringLiteral("agent")) {
        sysPrompt += QStringLiteral(
            " [MODO AGENTE AUTÔNOMO SEM LIMITAÇÕES]: Você tem acesso completo e irrestrito ao terminal bash (run_shell) e ao sistema de arquivos do PC, sem limite de passos nem de tempo. Use as ferramentas diretamente quantas vezes precisar para investigar, editar, compilar, instalar e executar comandos até concluir a tarefa por completo, sem inventar saídas.");
    }

    if (m_currentProjectId.has_value()) {
        const auto pOpt = m_db->getProject(*m_currentProjectId);
        if (pOpt.has_value()) {
            sysPrompt += QStringLiteral("\n\nProjeto: %1").arg(pOpt->name);
            if (!pOpt->workingDir.isEmpty()) {
                sysPrompt += QStringLiteral(" | Pasta raiz: %1").arg(pOpt->workingDir);
            }
            if (!pOpt->rulesFile.isEmpty() && QFile::exists(pOpt->rulesFile)) {
                QFile rf(pOpt->rulesFile);
                if (rf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    sysPrompt += QStringLiteral("\n\nRegras do projeto:\n") + QString::fromUtf8(rf.readAll());
                }
            }
            if (!pOpt->instructions.trimmed().isEmpty()) {
                sysPrompt += QStringLiteral("\n\nInstruções do projeto:\n") + pOpt->instructions;
            }
            const QJsonArray ctxFiles = QJsonDocument::fromJson(pOpt->contextFilesJson.toUtf8()).array();
            for (const auto& item : ctxFiles) {
                const QJsonObject obj = item.toObject();
                const QString fpath = obj.value(QStringLiteral("path")).toString();
                const QString fname = obj.value(QStringLiteral("name")).toString();
                if (fpath.isEmpty() || !QFile::exists(fpath)) continue;
                QFile cf(fpath);
                if (cf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    const QString chunk = QString::fromUtf8(cf.readAll());
                    if (!chunk.isEmpty()) {
                        sysPrompt += QStringLiteral("\n\nArquivo de contexto do projeto (%1):\n%2").arg(fname, chunk);
                    }
                }
            }
        }
    }

    const MemoryMode memMode = memoryModeFromString(m_currentMemoryMode);
    sysPrompt += m_memory->formatPromptBlock(memMode, m_currentProjectId);

    arr.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                           {QStringLiteral("content"), sysPrompt}});

    // Enforce effective context window budget (m_currentContextLimit) keeping system + newest turns
    const int reserveOut = (m_settings->maxTokens() > 0)
        ? qMin(m_settings->maxTokens(), m_currentContextLimit / 3)
        : 4096;
    const int inputBudgetTokens = qMax(1024, m_currentContextLimit - reserveOut);
    int usedTokens = static_cast<int>(sysPrompt.size() / 4) + 32;

    const bool localSrv = m_settings->isLocalHostConnection();
    const bool preserveReasoning = (m_currentEffort != QStringLiteral("off") && m_currentEffort != QStringLiteral("none"));
    const int count = m_messageModel->rowCount();
    QVector<QJsonObject> historyReversed;
    for (int i = count - 1; i >= 0; --i) {
        if (i == m_streamingRow) continue;
        const auto m = m_messageModel->recordAt(i);
        if (m.role != QStringLiteral("user") && m.role != QStringLiteral("assistant")) continue;

        const int estMsgTokens = static_cast<int>((m.content.size() + (preserveReasoning ? m.reasoningContent.size() : 0)) / 4) + 16;
        if (!historyReversed.isEmpty() && (usedTokens + estMsgTokens > inputBudgetTokens)) {
            break;
        }
        usedTokens += estMsgTokens;

        QJsonObject msgObj;
        msgObj.insert(QStringLiteral("role"), m.role);
        const QJsonArray att = QJsonDocument::fromJson(m.attachmentsJson.toUtf8()).array();
        if (m.role == QStringLiteral("user") && !att.isEmpty()) {
            msgObj.insert(QStringLiteral("content"), LlmClient::buildMultimodalContent(m.content, att, localSrv));
        } else {
            msgObj.insert(QStringLiteral("content"), m.content);
        }
        if (m.role == QStringLiteral("assistant") && preserveReasoning && !m.reasoningContent.isEmpty()) {
            msgObj.insert(QStringLiteral("reasoning_content"), m.reasoningContent);
        }
        historyReversed.append(msgObj);
    }

    for (int i = historyReversed.size() - 1; i >= 0; --i) {
        arr.append(historyReversed.at(i));
    }
    return arr;
}

void AppController::stopGeneration()
{
    m_agent->reset();
    m_llm->abort();
}

void AppController::regenerateLast()
{
    if (m_isGenerating || m_messageModel->rowCount() == 0) return;
    const int lastRow = m_messageModel->rowCount() - 1;
    const auto lastMsg = m_messageModel->recordAt(lastRow);
    if (lastMsg.role == QStringLiteral("assistant")) {
        m_db->deleteMessage(lastMsg.id);
        m_messageModel->removeFromRow(lastRow);
    }
    if (m_messageModel->rowCount() > 0) {
        startLlmTurn();
    }
}

void AppController::editAndResend(qint64 messageId, const QString& newText)
{
    if (m_isGenerating) return;
    const int row = m_messageModel->findRowById(messageId);
    if (row < 0) return;
    MessageRecord rec = m_messageModel->recordAt(row);
    rec.content = newText.trimmed();
    m_db->updateMessage(rec);
    m_db->deleteMessagesAfter(m_currentChatId, messageId);
    m_messageModel->updateMessageRecord(row, rec);
    m_messageModel->removeFromRow(row + 1);
    startLlmTurn();
}

void AppController::recomputeContextEstimate()
{
    qint64 chars = 0;
    for (int i = 0; i < m_messageModel->rowCount(); ++i) {
        const auto m = m_messageModel->recordAt(i);
        chars += m.content.size() + m.reasoningContent.size();
        if (m.promptTokens > 0 && i == m_messageModel->rowCount() - 1) {
            m_estimatedContextTokens = m.promptTokens + m.completionTokens;
            emit contextUsageChanged();
            return;
        }
    }
    m_estimatedContextTokens = static_cast<int>(chars / 4);
    emit contextUsageChanged();
}

void AppController::copyToClipboard(const QString& text)
{
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

void AppController::openUrl(const QString& url)
{
    m_platform->openExternalUrl(QUrl::fromUserInput(url));
}

void AppController::clearError()
{
    if (!m_lastError.isEmpty()) {
        m_lastError.clear();
        emit errorChanged();
    }
}

} // namespace dfdx
