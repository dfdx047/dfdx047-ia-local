// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QString>
#include <QVector>
#include <cstdint>
#include <optional>
#include <sqlite3.h>

namespace dfdx {

enum class MemoryMode {
    ProjectOnly = 0,
    GlobalAndProject = 1,
    GlobalOnly = 2,
    Off = 3
};

enum class PermissionMode {
    AskAll = 0,
    ReadFreeAskWriteShell = 1,
    AutonomousInProject = 2
};

inline QString memoryModeToString(MemoryMode m) {
    switch (m) {
        case MemoryMode::ProjectOnly: return QStringLiteral("project_only");
        case MemoryMode::GlobalAndProject: return QStringLiteral("global_and_project");
        case MemoryMode::GlobalOnly: return QStringLiteral("global_only");
        case MemoryMode::Off: return QStringLiteral("off");
    }
    return QStringLiteral("global_only");
}

inline MemoryMode memoryModeFromString(const QString& s, MemoryMode fallback = MemoryMode::GlobalOnly) {
    if (s == QStringLiteral("project_only")) return MemoryMode::ProjectOnly;
    if (s == QStringLiteral("global_and_project")) return MemoryMode::GlobalAndProject;
    if (s == QStringLiteral("global_only")) return MemoryMode::GlobalOnly;
    if (s == QStringLiteral("off")) return MemoryMode::Off;
    return fallback;
}

inline QString permissionModeToString(PermissionMode p) {
    switch (p) {
        case PermissionMode::AskAll: return QStringLiteral("ask_all");
        case PermissionMode::ReadFreeAskWriteShell: return QStringLiteral("read_free");
        case PermissionMode::AutonomousInProject: return QStringLiteral("autonomous");
    }
    return QStringLiteral("read_free");
}

inline PermissionMode permissionModeFromString(const QString& s) {
    if (s == QStringLiteral("ask_all")) return PermissionMode::AskAll;
    if (s == QStringLiteral("autonomous")) return PermissionMode::AutonomousInProject;
    return PermissionMode::ReadFreeAskWriteShell;
}

struct ProjectRecord {
    int64_t id = 0;
    QString name;
    QString description;
    QString workingDir;
    QString rulesFile;
    QString instructions;
    QString contextFilesJson = QStringLiteral("[]");
    QString defaultExecutionMode; // empty = inherit global, or "chat" | "plan" | "agent"
    MemoryMode memoryMode = MemoryMode::ProjectOnly;
    PermissionMode permissionMode = PermissionMode::ReadFreeAskWriteShell;
    QString createdAt;
    QString updatedAt;
};

struct ChatRecord {
    int64_t id = 0;
    std::optional<int64_t> projectId;
    QString title;
    QString memoryModeOverride; // empty = inherit project or global_only
    QString reasoningEffort = QStringLiteral("high");
    bool webSearchEnabled = false;
    bool agentModeEnabled = false;
    QString executionMode; // "chat" | "plan" | "agent" (empty = infer from agentModeEnabled)
    int artifactsEnabledOverride = -1; // -1 = inherit global, 0 = off, 1 = on
    int mdSummaryEnabledOverride = -1; // -1 = inherit global, 0 = off, 1 = on
    int contextLimit = 262144;
    int lastPromptTokens = 0;
    int lastCompletionTokens = 0;
    int contextTokensUsed = 0;
    int64_t compactedBeforeMessageId = 0;
    QString compactionSummary;
    int compactionCount = 0;
    QString lastCompactedAt;
    bool pinned = false;
    bool titleManual = false;
    bool titleGenerated = false;
    QString createdAt;
    QString updatedAt;
};

struct MessageRecord {
    int64_t id = 0;
    int64_t chatId = 0;
    QString role; // system | user | assistant | tool
    QString content;
    QString reasoningContent;
    QString attachmentsJson;
    QString toolCallsJson;
    QString sourcesJson;
    QString segmentsJson;
    int promptTokens = 0;
    int completionTokens = 0;
    double tokPerSec = 0.0;
    int64_t elapsedMs = 0;
    QString status = QStringLiteral("done"); // done | streaming | interrupted | error
    QString createdAt;
};

struct MemoryRecord {
    int64_t id = 0;
    QString scope; // "global" | "project"
    std::optional<int64_t> projectId;
    QString title;
    QString content;
    bool pinned = false;
    QString source; // "user" | "agent"
    QString createdAt;
    QString updatedAt;
};

struct ServerProfileRecord {
    int64_t id = 0;
    QString name;
    bool isRemote = false;
    QString host = QStringLiteral("127.0.0.1");
    int port = 8080;
    QString apiKey = QStringLiteral("sk-local");
    QString modelAlias = QStringLiteral("local");
    QString modelPath;
    QString profPath;
    int maxContext = 262144;
    QString kvCache = QStringLiteral("int8");
    int ramReserveMiB = 3072;
    int vramReserveMiB = 0;
    QString pleIo = QStringLiteral("direct");
    bool residentExperts = true;
    QString drafter = QStringLiteral("dflash2");
    int specTokens = 8;
    QString visionMode = QStringLiteral("dynamic");
    QString defaultEffort = QStringLiteral("high");
    QString extraArgs;
    bool isActive = false;
};

struct ArtifactRecord {
    QString id;
    int64_t chatId = 0;
    std::optional<int64_t> projectId;
    QString title;
    QString kind; // html | react | qml | svg | markdown | code | csv
    QString language;
    QString filePath; // optional disk path linked to this artifact (e.g. RESUMO_SESSAO.md, README.md, RELEASE_EN.md)
    bool isSessionSummary = false;
    int currentVersion = 1;
    QString createdAt;
    QString updatedAt;
};

struct ArtifactVersionRecord {
    int64_t id = 0;
    QString artifactId;
    int version = 1;
    QString content;
    QString summary;
    QString createdAt;
};

struct ChatActivityRecord {
    int64_t chatId = 0;
    QString filesJson = QStringLiteral("[]");
    QString timelineJson = QStringLiteral("[]");
    QString updatedAt;
};

class Database {
public:
    Database() = default;
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open(const QString& dbPath);
    void close();
    bool isOpen() const { return m_db != nullptr; }
    QString lastError() const { return m_lastError; }
    QString dbPath() const { return m_dbPath; }

    // Projects
    int64_t createProject(const ProjectRecord& p);
    bool updateProject(const ProjectRecord& p);
    bool deleteProject(int64_t projectId);
    QVector<ProjectRecord> listProjects();
    std::optional<ProjectRecord> getProject(int64_t projectId);

    // Chats
    int64_t createChat(const ChatRecord& c);
    bool updateChat(const ChatRecord& c);
    bool updateChatTitle(int64_t chatId, const QString& title, bool titleManual, bool titleGenerated);
    bool moveChatToProject(int64_t chatId, std::optional<int64_t> targetProjectId);
    bool moveChatToProject(const QString& chatId, const QString& targetProjectId);
    int64_t branchChatFromMessage(int64_t chatId, int64_t messageId);
    bool updateChatContextUsage(int64_t chatId, int promptTokens, int completionTokens, int contextTokensUsed);
    bool updateChatCompaction(int64_t chatId, int64_t compactedBeforeMessageId, const QString& summary, int compactionCount);
    int64_t commitCompactionAtomic(int64_t chatId,
                                   int64_t compactedBeforeMessageId,
                                   const QString& summary,
                                   int compactionCount,
                                   int contextTokensUsed,
                                   const MessageRecord& dividerMsg);
    bool deleteChat(int64_t chatId);
    QVector<ChatRecord> listChats(std::optional<int64_t> projectId = std::nullopt, bool onlyStandalone = false);
    std::optional<ChatRecord> getChat(int64_t chatId);

    // Messages
    int64_t insertMessage(const MessageRecord& m);
    bool updateMessage(const MessageRecord& m);
    int recoverInterruptedMessages();
    bool deleteMessagesAfter(int64_t chatId, int64_t messageId);
    bool deleteMessage(int64_t messageId);
    QVector<MessageRecord> listMessages(int64_t chatId);

    // Memories
    int64_t insertMemory(const MemoryRecord& m);
    bool updateMemory(const MemoryRecord& m);
    bool deleteMemory(int64_t memoryId);
    QVector<MemoryRecord> listMemories(const QString& scopeFilter = QString(),
                                       std::optional<int64_t> projectId = std::nullopt,
                                       const QString& searchQuery = QString());

    // Server Profiles
    int64_t upsertServerProfile(const ServerProfileRecord& sp);
    bool deleteServerProfile(int64_t id);
    bool setActiveServerProfile(int64_t id);
    QVector<ServerProfileRecord> listServerProfiles();
    std::optional<ServerProfileRecord> getActiveServerProfile();

    // Artifacts
    bool createArtifact(const ArtifactRecord& a, const QString& initialContent, const QString& summary);
    bool addArtifactVersion(const QString& artifactId, int version, const QString& content, const QString& summary,
                            const QString& newTitle = QString(), const QString& newKind = QString(), const QString& newLang = QString());
    bool updateArtifactFileLink(const QString& artifactId, const QString& filePath, bool isSessionSummary);
    bool renameArtifact(const QString& artifactId, const QString& newTitle);
    bool deleteArtifact(const QString& artifactId);
    QVector<ArtifactRecord> listArtifactsForChat(int64_t chatId);
    QVector<ArtifactRecord> listArtifactsForProject(int64_t projectId);
    std::optional<ArtifactRecord> getArtifact(const QString& artifactId);
    std::optional<ArtifactRecord> findArtifactByFilePath(int64_t chatId, const QString& filePath);
    std::optional<ArtifactRecord> findSessionSummaryArtifact(int64_t chatId);
    QVector<ArtifactVersionRecord> listArtifactVersions(const QString& artifactId);
    std::optional<ArtifactVersionRecord> getArtifactVersion(const QString& artifactId, int version);

    // Chat Activity persistence
    bool saveChatActivity(const ChatActivityRecord& rec);
    std::optional<ChatActivityRecord> getChatActivity(int64_t chatId);
    bool clearChatActivity(int64_t chatId);

    bool backupToFile(const QString& destPath);

private:
    bool initSchema();
    bool execSimple(const char* sql);
    static QString utcNowIso();

    sqlite3* m_db = nullptr;
    QString m_dbPath;
    QString m_lastError;
};

} // namespace dfdx
