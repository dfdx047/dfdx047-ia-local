// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/Database.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace dfdx {

namespace {

struct StmtGuard {
    sqlite3_stmt* stmt = nullptr;
    ~StmtGuard() {
        if (stmt) sqlite3_finalize(stmt);
    }
};

QString colText(sqlite3_stmt* stmt, int col) {
    const unsigned char* txt = sqlite3_column_text(stmt, col);
    return txt ? QString::fromUtf8(reinterpret_cast<const char*>(txt)) : QString();
}

std::optional<int64_t> colOptInt64(sqlite3_stmt* stmt, int col) {
    if (sqlite3_column_type(stmt, col) == SQLITE_NULL) return std::nullopt;
    return sqlite3_column_int64(stmt, col);
}

void bindText(sqlite3_stmt* stmt, int idx, const QString& val) {
    const QByteArray utf8 = val.toUtf8();
    sqlite3_bind_text(stmt, idx, utf8.constData(), utf8.size(), SQLITE_TRANSIENT);
}

void bindOptInt64(sqlite3_stmt* stmt, int idx, const std::optional<int64_t>& val) {
    if (val.has_value()) {
        sqlite3_bind_int64(stmt, idx, *val);
    } else {
        sqlite3_bind_null(stmt, idx);
    }
}

} // namespace

Database::~Database()
{
    close();
}

QString Database::utcNowIso()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

bool Database::open(const QString& dbPath)
{
    close();
    QDir().mkpath(QFileInfo(dbPath).absolutePath());
    m_dbPath = dbPath;

    const QByteArray pathUtf8 = dbPath.toUtf8();
    if (sqlite3_open_v2(pathUtf8.constData(),
                        &m_db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                        nullptr) != SQLITE_OK) {
        m_lastError = m_db ? QString::fromUtf8(sqlite3_errmsg(m_db)) : QStringLiteral("sqlite3_open_v2 failed");
        close();
        return false;
    }

    sqlite3_busy_timeout(m_db, 5000);
    execSimple("PRAGMA busy_timeout = 5000;");
    execSimple("PRAGMA journal_mode = WAL;");
    execSimple("PRAGMA synchronous = NORMAL;");
    execSimple("PRAGMA foreign_keys = ON;");
    execSimple("PRAGMA cache_size = -2000;"); // Cap SQLite page cache to ~2 MiB

    if (!initSchema()) {
        return false;
    }
    recoverInterruptedMessages();
    return true;
}

void Database::close()
{
    if (m_db) {
        sqlite3_close_v2(m_db);
        m_db = nullptr;
    }
}

bool Database::execSimple(const char* sql)
{
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        m_lastError = errMsg ? QString::fromUtf8(errMsg) : QString::fromUtf8(sqlite3_errmsg(m_db));
        if (errMsg) sqlite3_free(errMsg);
        return false;
    }
    return true;
}

bool Database::initSchema()
{
    const char* ddl = R"SQL(
        CREATE TABLE IF NOT EXISTS projects (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL,
            description TEXT NOT NULL DEFAULT '',
            working_dir TEXT NOT NULL DEFAULT '',
            rules_file TEXT NOT NULL DEFAULT '',
            instructions TEXT NOT NULL DEFAULT '',
            context_files_json TEXT NOT NULL DEFAULT '[]',
            default_execution_mode TEXT NOT NULL DEFAULT '',
            memory_mode TEXT NOT NULL DEFAULT 'project_only',
            permission_mode TEXT NOT NULL DEFAULT 'read_free',
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );

        CREATE TABLE IF NOT EXISTS chats (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            project_id INTEGER REFERENCES projects(id) ON DELETE CASCADE,
            title TEXT NOT NULL,
            memory_mode_override TEXT NOT NULL DEFAULT '',
            reasoning_effort TEXT NOT NULL DEFAULT 'high',
            web_search_enabled INTEGER NOT NULL DEFAULT 0,
            agent_mode_enabled INTEGER NOT NULL DEFAULT 0,
            execution_mode TEXT NOT NULL DEFAULT '',
            artifacts_enabled INTEGER NOT NULL DEFAULT -1,
            md_summary_enabled INTEGER NOT NULL DEFAULT -1,
            context_limit INTEGER NOT NULL DEFAULT 262144,
            last_prompt_tokens INTEGER NOT NULL DEFAULT 0,
            last_completion_tokens INTEGER NOT NULL DEFAULT 0,
            context_tokens_used INTEGER NOT NULL DEFAULT 0,
            compacted_before_message_id INTEGER NOT NULL DEFAULT 0,
            compaction_summary TEXT NOT NULL DEFAULT '',
            compaction_count INTEGER NOT NULL DEFAULT 0,
            last_compacted_at TEXT NOT NULL DEFAULT '',
            pinned INTEGER NOT NULL DEFAULT 0,
            title_manual INTEGER NOT NULL DEFAULT 0,
            title_generated INTEGER NOT NULL DEFAULT 0,
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );

        CREATE INDEX IF NOT EXISTS idx_chats_project ON chats(project_id, updated_at DESC);

        CREATE TABLE IF NOT EXISTS messages (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            chat_id INTEGER NOT NULL REFERENCES chats(id) ON DELETE CASCADE,
            role TEXT NOT NULL,
            content TEXT NOT NULL DEFAULT '',
            reasoning_content TEXT NOT NULL DEFAULT '',
            attachments_json TEXT NOT NULL DEFAULT '[]',
            tool_calls_json TEXT NOT NULL DEFAULT '[]',
            sources_json TEXT NOT NULL DEFAULT '[]',
            segments_json TEXT NOT NULL DEFAULT '[]',
            prompt_tokens INTEGER NOT NULL DEFAULT 0,
            completion_tokens INTEGER NOT NULL DEFAULT 0,
            tok_per_sec REAL NOT NULL DEFAULT 0.0,
            elapsed_ms INTEGER NOT NULL DEFAULT 0,
            status TEXT NOT NULL DEFAULT 'done',
            created_at TEXT NOT NULL
        );

        CREATE INDEX IF NOT EXISTS idx_messages_chat ON messages(chat_id, id ASC);

        CREATE TABLE IF NOT EXISTS memories (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            scope TEXT NOT NULL CHECK (scope IN ('global', 'project')),
            project_id INTEGER REFERENCES projects(id) ON DELETE CASCADE,
            title TEXT NOT NULL,
            content TEXT NOT NULL,
            pinned INTEGER NOT NULL DEFAULT 0,
            source TEXT NOT NULL DEFAULT 'user',
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );

        CREATE INDEX IF NOT EXISTS idx_memories_scope ON memories(scope, project_id, pinned DESC, updated_at DESC);

        CREATE TABLE IF NOT EXISTS server_profiles (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL UNIQUE,
            is_remote INTEGER NOT NULL DEFAULT 0,
            host TEXT NOT NULL DEFAULT '127.0.0.1',
            port INTEGER NOT NULL DEFAULT 8080,
            api_key TEXT NOT NULL DEFAULT 'sk-local',
            model_alias TEXT NOT NULL DEFAULT 'local',
            model_path TEXT NOT NULL DEFAULT '',
            prof_path TEXT NOT NULL DEFAULT '',
            max_context INTEGER NOT NULL DEFAULT 262144,
            kv_cache TEXT NOT NULL DEFAULT 'int8',
            ram_reserve_mib INTEGER NOT NULL DEFAULT 3072,
            vram_reserve_mib INTEGER NOT NULL DEFAULT 0,
            ple_io TEXT NOT NULL DEFAULT 'direct',
            resident_experts INTEGER NOT NULL DEFAULT 1,
            drafter TEXT NOT NULL DEFAULT 'dflash2',
            spec_tokens INTEGER NOT NULL DEFAULT 8,
            vision_mode TEXT NOT NULL DEFAULT 'dynamic',
            default_effort TEXT NOT NULL DEFAULT 'high',
            extra_args TEXT NOT NULL DEFAULT '',
            is_active INTEGER NOT NULL DEFAULT 0
        );

        CREATE TABLE IF NOT EXISTS artifacts (
            id TEXT PRIMARY KEY,
            chat_id INTEGER NOT NULL REFERENCES chats(id) ON DELETE CASCADE,
            project_id INTEGER REFERENCES projects(id) ON DELETE SET NULL,
            title TEXT NOT NULL,
            kind TEXT NOT NULL DEFAULT 'code',
            language TEXT NOT NULL DEFAULT '',
            file_path TEXT NOT NULL DEFAULT '',
            is_session_summary INTEGER NOT NULL DEFAULT 0,
            current_version INTEGER NOT NULL DEFAULT 1,
            created_at TEXT NOT NULL,
            updated_at TEXT NOT NULL
        );

        CREATE INDEX IF NOT EXISTS idx_artifacts_chat ON artifacts(chat_id, updated_at DESC);
        CREATE INDEX IF NOT EXISTS idx_artifacts_project ON artifacts(project_id, updated_at DESC);

        CREATE TABLE IF NOT EXISTS artifact_versions (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            artifact_id TEXT NOT NULL REFERENCES artifacts(id) ON DELETE CASCADE,
            version INTEGER NOT NULL,
            content TEXT NOT NULL DEFAULT '',
            summary TEXT NOT NULL DEFAULT '',
            created_at TEXT NOT NULL,
            UNIQUE(artifact_id, version)
        );

        CREATE INDEX IF NOT EXISTS idx_artifact_versions_art ON artifact_versions(artifact_id, version ASC);

        CREATE TABLE IF NOT EXISTS chat_activities (
            chat_id INTEGER PRIMARY KEY REFERENCES chats(id) ON DELETE CASCADE,
            files_json TEXT NOT NULL DEFAULT '[]',
            timeline_json TEXT NOT NULL DEFAULT '[]',
            updated_at TEXT NOT NULL
        );
    )SQL";

    if (!execSimple(ddl)) {
        return false;
    }
    // Non-destructive migrations for existing DBs
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN execution_mode TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN artifacts_enabled INTEGER NOT NULL DEFAULT -1;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN md_summary_enabled INTEGER NOT NULL DEFAULT -1;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE artifacts ADD COLUMN file_path TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE artifacts ADD COLUMN is_session_summary INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN pinned INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN last_prompt_tokens INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN last_completion_tokens INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN context_tokens_used INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN compacted_before_message_id INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN compaction_summary TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN compaction_count INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN last_compacted_at TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE messages ADD COLUMN status TEXT NOT NULL DEFAULT 'done';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE messages ADD COLUMN segments_json TEXT NOT NULL DEFAULT '[]';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE projects ADD COLUMN instructions TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE projects ADD COLUMN context_files_json TEXT NOT NULL DEFAULT '[]';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE projects ADD COLUMN default_execution_mode TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN title_manual INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN title_generated INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    return true;
}

int64_t Database::createProject(const ProjectRecord& p)
{
    const QString now = utcNowIso();
    StmtGuard g;
    const char* sql = "INSERT INTO projects(name, description, working_dir, rules_file, instructions, context_files_json, default_execution_mode, memory_mode, permission_mode, created_at, updated_at) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    bindText(g.stmt, 1, p.name);
    bindText(g.stmt, 2, p.description);
    bindText(g.stmt, 3, p.workingDir);
    bindText(g.stmt, 4, p.rulesFile);
    bindText(g.stmt, 5, p.instructions);
    bindText(g.stmt, 6, p.contextFilesJson.isEmpty() ? QStringLiteral("[]") : p.contextFilesJson);
    bindText(g.stmt, 7, p.defaultExecutionMode);
    bindText(g.stmt, 8, memoryModeToString(p.memoryMode));
    bindText(g.stmt, 9, permissionModeToString(p.permissionMode));
    bindText(g.stmt, 10, now);
    bindText(g.stmt, 11, now);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) {
        m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
        return 0;
    }
    return sqlite3_last_insert_rowid(m_db);
}

bool Database::updateProject(const ProjectRecord& p)
{
    StmtGuard g;
    const char* sql = "UPDATE projects SET name=?, description=?, working_dir=?, rules_file=?, instructions=?, context_files_json=?, default_execution_mode=?, memory_mode=?, permission_mode=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, p.name);
    bindText(g.stmt, 2, p.description);
    bindText(g.stmt, 3, p.workingDir);
    bindText(g.stmt, 4, p.rulesFile);
    bindText(g.stmt, 5, p.instructions);
    bindText(g.stmt, 6, p.contextFilesJson.isEmpty() ? QStringLiteral("[]") : p.contextFilesJson);
    bindText(g.stmt, 7, p.defaultExecutionMode);
    bindText(g.stmt, 8, memoryModeToString(p.memoryMode));
    bindText(g.stmt, 9, permissionModeToString(p.permissionMode));
    bindText(g.stmt, 10, utcNowIso());
    sqlite3_bind_int64(g.stmt, 11, p.id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::deleteProject(int64_t projectId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM projects WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, projectId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QVector<ProjectRecord> Database::listProjects()
{
    QVector<ProjectRecord> out;
    StmtGuard g;
    const char* sql = "SELECT id, name, description, working_dir, rules_file, instructions, context_files_json, default_execution_mode, memory_mode, permission_mode, created_at, updated_at "
                      "FROM projects ORDER BY updated_at DESC, id DESC;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        ProjectRecord p;
        p.id = sqlite3_column_int64(g.stmt, 0);
        p.name = colText(g.stmt, 1);
        p.description = colText(g.stmt, 2);
        p.workingDir = colText(g.stmt, 3);
        p.rulesFile = colText(g.stmt, 4);
        p.instructions = colText(g.stmt, 5);
        p.contextFilesJson = colText(g.stmt, 6);
        if (p.contextFilesJson.isEmpty()) p.contextFilesJson = QStringLiteral("[]");
        p.defaultExecutionMode = colText(g.stmt, 7);
        p.memoryMode = memoryModeFromString(colText(g.stmt, 8), MemoryMode::ProjectOnly);
        p.permissionMode = permissionModeFromString(colText(g.stmt, 9));
        p.createdAt = colText(g.stmt, 10);
        p.updatedAt = colText(g.stmt, 11);
        out.append(p);
    }
    return out;
}

std::optional<ProjectRecord> Database::getProject(int64_t projectId)
{
    StmtGuard g;
    const char* sql = "SELECT id, name, description, working_dir, rules_file, instructions, context_files_json, default_execution_mode, memory_mode, permission_mode, created_at, updated_at "
                      "FROM projects WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, projectId);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ProjectRecord p;
    p.id = sqlite3_column_int64(g.stmt, 0);
    p.name = colText(g.stmt, 1);
    p.description = colText(g.stmt, 2);
    p.workingDir = colText(g.stmt, 3);
    p.rulesFile = colText(g.stmt, 4);
    p.instructions = colText(g.stmt, 5);
    p.contextFilesJson = colText(g.stmt, 6);
    if (p.contextFilesJson.isEmpty()) p.contextFilesJson = QStringLiteral("[]");
    p.defaultExecutionMode = colText(g.stmt, 7);
    p.memoryMode = memoryModeFromString(colText(g.stmt, 8), MemoryMode::ProjectOnly);
    p.permissionMode = permissionModeFromString(colText(g.stmt, 9));
    p.createdAt = colText(g.stmt, 10);
    p.updatedAt = colText(g.stmt, 11);
    return p;
}

int64_t Database::createChat(const ChatRecord& c)
{
    const QString now = utcNowIso();
    StmtGuard g;
    const char* sql = "INSERT INTO chats(project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, artifacts_enabled, md_summary_enabled, context_limit, last_prompt_tokens, last_completion_tokens, context_tokens_used, compacted_before_message_id, compaction_summary, compaction_count, last_compacted_at, pinned, title_manual, title_generated, created_at, updated_at) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    bindOptInt64(g.stmt, 1, c.projectId);
    bindText(g.stmt, 2, c.title.isEmpty() ? QStringLiteral("Novo Chat") : c.title);
    bindText(g.stmt, 3, c.memoryModeOverride);
    bindText(g.stmt, 4, c.reasoningEffort.isEmpty() ? QStringLiteral("high") : c.reasoningEffort);
    sqlite3_bind_int(g.stmt, 5, c.webSearchEnabled ? 1 : 0);
    sqlite3_bind_int(g.stmt, 6, c.agentModeEnabled ? 1 : 0);
    bindText(g.stmt, 7, c.executionMode);
    sqlite3_bind_int(g.stmt, 8, c.artifactsEnabledOverride);
    sqlite3_bind_int(g.stmt, 9, c.mdSummaryEnabledOverride);
    sqlite3_bind_int(g.stmt, 10, c.contextLimit > 0 ? c.contextLimit : 262144);
    sqlite3_bind_int(g.stmt, 11, qMax(0, c.lastPromptTokens));
    sqlite3_bind_int(g.stmt, 12, qMax(0, c.lastCompletionTokens));
    sqlite3_bind_int(g.stmt, 13, qMax(0, c.contextTokensUsed));
    sqlite3_bind_int64(g.stmt, 14, qMax<int64_t>(0, c.compactedBeforeMessageId));
    bindText(g.stmt, 15, c.compactionSummary);
    sqlite3_bind_int(g.stmt, 16, qMax(0, c.compactionCount));
    bindText(g.stmt, 17, c.lastCompactedAt);
    sqlite3_bind_int(g.stmt, 18, c.pinned ? 1 : 0);
    sqlite3_bind_int(g.stmt, 19, c.titleManual ? 1 : 0);
    sqlite3_bind_int(g.stmt, 20, c.titleGenerated ? 1 : 0);
    bindText(g.stmt, 21, now);
    bindText(g.stmt, 22, now);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(m_db);
}

bool Database::updateChat(const ChatRecord& c)
{
    StmtGuard g;
    const char* sql = "UPDATE chats SET project_id=?, title=?, memory_mode_override=?, reasoning_effort=?, web_search_enabled=?, agent_mode_enabled=?, execution_mode=?, artifacts_enabled=?, md_summary_enabled=?, context_limit=?, last_prompt_tokens=?, last_completion_tokens=?, context_tokens_used=?, compacted_before_message_id=?, compaction_summary=?, compaction_count=?, last_compacted_at=?, pinned=?, title_manual=?, title_generated=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindOptInt64(g.stmt, 1, c.projectId);
    bindText(g.stmt, 2, c.title);
    bindText(g.stmt, 3, c.memoryModeOverride);
    bindText(g.stmt, 4, c.reasoningEffort);
    sqlite3_bind_int(g.stmt, 5, c.webSearchEnabled ? 1 : 0);
    sqlite3_bind_int(g.stmt, 6, c.agentModeEnabled ? 1 : 0);
    bindText(g.stmt, 7, c.executionMode);
    sqlite3_bind_int(g.stmt, 8, c.artifactsEnabledOverride);
    sqlite3_bind_int(g.stmt, 9, c.mdSummaryEnabledOverride);
    sqlite3_bind_int(g.stmt, 10, c.contextLimit);
    sqlite3_bind_int(g.stmt, 11, qMax(0, c.lastPromptTokens));
    sqlite3_bind_int(g.stmt, 12, qMax(0, c.lastCompletionTokens));
    sqlite3_bind_int(g.stmt, 13, qMax(0, c.contextTokensUsed));
    sqlite3_bind_int64(g.stmt, 14, qMax<int64_t>(0, c.compactedBeforeMessageId));
    bindText(g.stmt, 15, c.compactionSummary);
    sqlite3_bind_int(g.stmt, 16, qMax(0, c.compactionCount));
    bindText(g.stmt, 17, c.lastCompactedAt);
    sqlite3_bind_int(g.stmt, 18, c.pinned ? 1 : 0);
    sqlite3_bind_int(g.stmt, 19, c.titleManual ? 1 : 0);
    sqlite3_bind_int(g.stmt, 20, c.titleGenerated ? 1 : 0);
    bindText(g.stmt, 21, utcNowIso());
    sqlite3_bind_int64(g.stmt, 22, c.id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::updateChatTitle(int64_t chatId, const QString& title, bool titleManual, bool titleGenerated)
{
    if (!m_db || chatId <= 0) return false;
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) return false;
    StmtGuard g;
    const char* sql = "UPDATE chats SET title=?, title_manual=?, title_generated=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, trimmed);
    sqlite3_bind_int(g.stmt, 2, titleManual ? 1 : 0);
    sqlite3_bind_int(g.stmt, 3, titleGenerated ? 1 : 0);
    bindText(g.stmt, 4, utcNowIso());
    sqlite3_bind_int64(g.stmt, 5, chatId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::moveChatToProject(int64_t chatId, std::optional<int64_t> targetProjectId)
{
    if (!m_db || chatId <= 0) {
        m_lastError = QStringLiteral("Chat inválido");
        return false;
    }

    const auto chatOpt = getChat(chatId);
    if (!chatOpt.has_value()) {
        m_lastError = QStringLiteral("Chat não encontrado");
        return false;
    }

    if (targetProjectId.has_value()) {
        if (*targetProjectId <= 0) {
            targetProjectId.reset();
        } else if (!getProject(*targetProjectId).has_value()) {
            m_lastError = QStringLiteral("Projeto de destino não encontrado");
            return false;
        }
    }

    // Safe no-op when chat is already in the target destination
    if (chatOpt->projectId == targetProjectId) {
        return true;
    }

    const QString now = utcNowIso();
    if (!execSimple("BEGIN IMMEDIATE;")) {
        return false;
    }

    bool ok = true;
    {
        StmtGuard g;
        const char* sql = "UPDATE chats SET project_id=?, updated_at=? WHERE id=?;";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            ok = false;
        } else {
            bindOptInt64(g.stmt, 1, targetProjectId);
            bindText(g.stmt, 2, now);
            sqlite3_bind_int64(g.stmt, 3, chatId);
            if (sqlite3_step(g.stmt) != SQLITE_DONE) {
                ok = false;
            }
        }
    }

    if (ok) {
        StmtGuard g;
        const char* sql = "UPDATE artifacts SET project_id=?, updated_at=? WHERE chat_id=?;";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            ok = false;
        } else {
            bindOptInt64(g.stmt, 1, targetProjectId);
            bindText(g.stmt, 2, now);
            sqlite3_bind_int64(g.stmt, 3, chatId);
            if (sqlite3_step(g.stmt) != SQLITE_DONE) {
                ok = false;
            }
        }
    }

    if (!ok || !execSimple("COMMIT;")) {
        m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
        execSimple("ROLLBACK;");
        return false;
    }
    return true;
}

bool Database::moveChatToProject(const QString& chatId, const QString& targetProjectId)
{
    bool chatOk = false;
    const int64_t cid = chatId.trimmed().toLongLong(&chatOk);
    if (!chatOk || cid <= 0) {
        m_lastError = QStringLiteral("ID de chat inválido");
        return false;
    }

    const QString targetTrim = targetProjectId.trimmed();
    std::optional<int64_t> targetOpt;
    if (!targetTrim.isEmpty() && targetTrim != QStringLiteral("0")) {
        bool projOk = false;
        const int64_t pid = targetTrim.toLongLong(&projOk);
        if (!projOk || pid < 0) {
            m_lastError = QStringLiteral("ID de projeto inválido");
            return false;
        }
        if (pid > 0) targetOpt = pid;
    }
    return moveChatToProject(cid, targetOpt);
}

bool Database::updateChatContextUsage(int64_t chatId, int promptTokens, int completionTokens, int contextTokensUsed)
{
    if (!m_db || chatId <= 0) return false;
    StmtGuard g;
    const char* sql = "UPDATE chats SET last_prompt_tokens=?, last_completion_tokens=?, context_tokens_used=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int(g.stmt, 1, qMax(0, promptTokens));
    sqlite3_bind_int(g.stmt, 2, qMax(0, completionTokens));
    sqlite3_bind_int(g.stmt, 3, qMax(0, contextTokensUsed));
    sqlite3_bind_int64(g.stmt, 4, chatId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::updateChatCompaction(int64_t chatId, int64_t compactedBeforeMessageId, const QString& summary, int compactionCount)
{
    if (!m_db || chatId <= 0) return false;
    StmtGuard g;
    const char* sql = "UPDATE chats SET compacted_before_message_id=?, compaction_summary=?, compaction_count=?, last_compacted_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, qMax<int64_t>(0, compactedBeforeMessageId));
    bindText(g.stmt, 2, summary);
    sqlite3_bind_int(g.stmt, 3, qMax(0, compactionCount));
    bindText(g.stmt, 4, compactedBeforeMessageId > 0 ? utcNowIso() : QString());
    sqlite3_bind_int64(g.stmt, 5, chatId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

int64_t Database::commitCompactionAtomic(int64_t chatId,
                                         int64_t compactedBeforeMessageId,
                                         const QString& summary,
                                         int compactionCount,
                                         int contextTokensUsed,
                                         const MessageRecord& dividerMsg)
{
    if (!m_db || chatId <= 0) return 0;
    const QString now = dividerMsg.createdAt.isEmpty() ? utcNowIso() : dividerMsg.createdAt;
    const QString st = dividerMsg.status.isEmpty() ? QStringLiteral("done") : dividerMsg.status;

    if (!execSimple("BEGIN IMMEDIATE;")) {
        return 0;
    }

    bool ok = true;
    int64_t dividerId = 0;

    {
        StmtGuard g;
        const char* sql =
            "UPDATE chats SET compacted_before_message_id=?, compaction_summary=?, compaction_count=?, "
            "last_compacted_at=?, last_prompt_tokens=0, last_completion_tokens=0, context_tokens_used=?, updated_at=? "
            "WHERE id=?;";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            ok = false;
        } else {
            sqlite3_bind_int64(g.stmt, 1, qMax<int64_t>(0, compactedBeforeMessageId));
            bindText(g.stmt, 2, summary);
            sqlite3_bind_int(g.stmt, 3, qMax(0, compactionCount));
            bindText(g.stmt, 4, now);
            sqlite3_bind_int(g.stmt, 5, qMax(0, contextTokensUsed));
            bindText(g.stmt, 6, now);
            sqlite3_bind_int64(g.stmt, 7, chatId);
            if (sqlite3_step(g.stmt) != SQLITE_DONE) {
                ok = false;
            }
        }
    }

    if (ok) {
        StmtGuard g;
        const char* sql =
            "INSERT INTO messages(chat_id, role, content, reasoning_content, attachments_json, tool_calls_json, "
            "sources_json, segments_json, prompt_tokens, completion_tokens, tok_per_sec, elapsed_ms, status, created_at) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            ok = false;
        } else {
            sqlite3_bind_int64(g.stmt, 1, chatId);
            bindText(g.stmt, 2, dividerMsg.role.isEmpty() ? QStringLiteral("compaction") : dividerMsg.role);
            bindText(g.stmt, 3, dividerMsg.content);
            bindText(g.stmt, 4, dividerMsg.reasoningContent);
            bindText(g.stmt, 5, dividerMsg.attachmentsJson.isEmpty() ? QStringLiteral("[]") : dividerMsg.attachmentsJson);
            bindText(g.stmt, 6, dividerMsg.toolCallsJson.isEmpty() ? QStringLiteral("[]") : dividerMsg.toolCallsJson);
            bindText(g.stmt, 7, dividerMsg.sourcesJson.isEmpty() ? QStringLiteral("[]") : dividerMsg.sourcesJson);
            bindText(g.stmt, 8, dividerMsg.segmentsJson.isEmpty() ? QStringLiteral("[]") : dividerMsg.segmentsJson);
            sqlite3_bind_int(g.stmt, 9, dividerMsg.promptTokens);
            sqlite3_bind_int(g.stmt, 10, dividerMsg.completionTokens);
            sqlite3_bind_double(g.stmt, 11, dividerMsg.tokPerSec);
            sqlite3_bind_int64(g.stmt, 12, dividerMsg.elapsedMs);
            bindText(g.stmt, 13, st);
            bindText(g.stmt, 14, now);
            if (sqlite3_step(g.stmt) != SQLITE_DONE) {
                ok = false;
            } else {
                dividerId = sqlite3_last_insert_rowid(m_db);
            }
        }
    }

    if (!ok || !execSimple("COMMIT;")) {
        m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
        execSimple("ROLLBACK;");
        return 0;
    }
    return dividerId;
}

bool Database::deleteChat(int64_t chatId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM chats WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

int64_t Database::branchChatFromMessage(int64_t chatId, int64_t messageId)
{
    if (!m_db || chatId <= 0 || messageId <= 0) {
        m_lastError = QStringLiteral("Parâmetros inválidos para ramificação.");
        return 0;
    }

    const auto srcOpt = getChat(chatId);
    if (!srcOpt.has_value()) {
        m_lastError = QStringLiteral("Chat original não encontrado.");
        return 0;
    }

    const auto allMsgs = listMessages(chatId);
    int cutoffIdx = -1;
    for (int i = 0; i < allMsgs.size(); ++i) {
        if (allMsgs[i].id == messageId) {
            cutoffIdx = i;
            break;
        }
    }
    if (cutoffIdx < 0) {
        m_lastError = QStringLiteral("Mensagem alvo não encontrada no chat.");
        return 0;
    }

    QString baseTitle = srcOpt->title.trimmed();
    const QString prefix = QStringLiteral("Ramificação: ");
    if (baseTitle.startsWith(prefix)) {
        baseTitle = baseTitle.mid(prefix.size()).trimmed();
    }
    if (baseTitle.isEmpty()) baseTitle = QStringLiteral("Conversa");
    const QString newTitle = prefix + baseTitle;

    const bool keepCompaction = (srcOpt->compactedBeforeMessageId > 0 && srcOpt->compactedBeforeMessageId <= messageId);
    const QString now = utcNowIso();

    if (!execSimple("BEGIN IMMEDIATE;")) {
        m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
        return 0;
    }

    int64_t newChatId = 0;
    bool ok = true;
    {
        StmtGuard g;
        const char* sql =
            "INSERT INTO chats(project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, "
            "agent_mode_enabled, execution_mode, artifacts_enabled, md_summary_enabled, context_limit, "
            "last_prompt_tokens, last_completion_tokens, context_tokens_used, compacted_before_message_id, "
            "compaction_summary, compaction_count, last_compacted_at, pinned, title_manual, title_generated, "
            "created_at, updated_at) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            ok = false;
        } else {
            bindOptInt64(g.stmt, 1, srcOpt->projectId);
            bindText(g.stmt, 2, newTitle);
            bindText(g.stmt, 3, srcOpt->memoryModeOverride);
            bindText(g.stmt, 4, srcOpt->reasoningEffort.isEmpty() ? QStringLiteral("high") : srcOpt->reasoningEffort);
            sqlite3_bind_int(g.stmt, 5, srcOpt->webSearchEnabled ? 1 : 0);
            sqlite3_bind_int(g.stmt, 6, srcOpt->agentModeEnabled ? 1 : 0);
            bindText(g.stmt, 7, srcOpt->executionMode);
            sqlite3_bind_int(g.stmt, 8, srcOpt->artifactsEnabledOverride);
            sqlite3_bind_int(g.stmt, 9, srcOpt->mdSummaryEnabledOverride);
            sqlite3_bind_int(g.stmt, 10, srcOpt->contextLimit > 0 ? srcOpt->contextLimit : 262144);
            sqlite3_bind_int(g.stmt, 11, 0);
            sqlite3_bind_int(g.stmt, 12, 0);
            sqlite3_bind_int(g.stmt, 13, 0);
            sqlite3_bind_int64(g.stmt, 14, 0);
            bindText(g.stmt, 15, keepCompaction ? srcOpt->compactionSummary : QString());
            sqlite3_bind_int(g.stmt, 16, keepCompaction ? qMax(0, srcOpt->compactionCount) : 0);
            bindText(g.stmt, 17, keepCompaction ? srcOpt->lastCompactedAt : QString());
            sqlite3_bind_int(g.stmt, 18, 0);
            sqlite3_bind_int(g.stmt, 19, 1);
            sqlite3_bind_int(g.stmt, 20, 1);
            bindText(g.stmt, 21, now);
            bindText(g.stmt, 22, now);
            if (sqlite3_step(g.stmt) != SQLITE_DONE) {
                ok = false;
            } else {
                newChatId = sqlite3_last_insert_rowid(m_db);
            }
        }
    }

    int64_t mappedCompactionAnchor = 0;
    if (ok && newChatId > 0) {
        StmtGuard g;
        const char* insSql =
            "INSERT INTO messages(chat_id, role, content, reasoning_content, attachments_json, tool_calls_json, "
            "sources_json, segments_json, prompt_tokens, completion_tokens, tok_per_sec, elapsed_ms, status, created_at) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
        if (sqlite3_prepare_v2(m_db, insSql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            ok = false;
        } else {
            for (int i = 0; i <= cutoffIdx && ok; ++i) {
                const auto& m = allMsgs[i];
                sqlite3_reset(g.stmt);
                sqlite3_clear_bindings(g.stmt);
                sqlite3_bind_int64(g.stmt, 1, newChatId);
                bindText(g.stmt, 2, m.role);
                bindText(g.stmt, 3, m.content);
                bindText(g.stmt, 4, m.reasoningContent);
                bindText(g.stmt, 5, m.attachmentsJson.isEmpty() ? QStringLiteral("[]") : m.attachmentsJson);
                bindText(g.stmt, 6, m.toolCallsJson.isEmpty() ? QStringLiteral("[]") : m.toolCallsJson);
                bindText(g.stmt, 7, m.sourcesJson.isEmpty() ? QStringLiteral("[]") : m.sourcesJson);
                bindText(g.stmt, 8, m.segmentsJson.isEmpty() ? QStringLiteral("[]") : m.segmentsJson);
                sqlite3_bind_int(g.stmt, 9, m.promptTokens);
                sqlite3_bind_int(g.stmt, 10, m.completionTokens);
                sqlite3_bind_double(g.stmt, 11, m.tokPerSec);
                sqlite3_bind_int64(g.stmt, 12, m.elapsedMs);
                bindText(g.stmt, 13, m.status.isEmpty() ? QStringLiteral("done") : m.status);
                bindText(g.stmt, 14, m.createdAt.isEmpty() ? now : m.createdAt);
                if (sqlite3_step(g.stmt) != SQLITE_DONE) {
                    ok = false;
                } else {
                    const int64_t clonedMsgId = sqlite3_last_insert_rowid(m_db);
                    if (keepCompaction && mappedCompactionAnchor == 0 && m.id >= srcOpt->compactedBeforeMessageId) {
                        mappedCompactionAnchor = clonedMsgId;
                    }
                }
            }
        }
    }

    if (ok && keepCompaction && mappedCompactionAnchor > 0) {
        StmtGuard u;
        if (sqlite3_prepare_v2(m_db, "UPDATE chats SET compacted_before_message_id=? WHERE id=?;", -1, &u.stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(u.stmt, 1, mappedCompactionAnchor);
            sqlite3_bind_int64(u.stmt, 2, newChatId);
            if (sqlite3_step(u.stmt) != SQLITE_DONE) {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (!ok || !execSimple("COMMIT;")) {
        m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
        execSimple("ROLLBACK;");
        return 0;
    }
    return newChatId;
}

QVector<ChatRecord> Database::listChats(std::optional<int64_t> projectId, bool onlyStandalone)
{
    QVector<ChatRecord> out;
    StmtGuard g;
    const char* sql = nullptr;
    if (onlyStandalone) {
        sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, artifacts_enabled, md_summary_enabled, context_limit, last_prompt_tokens, last_completion_tokens, context_tokens_used, compacted_before_message_id, compaction_summary, compaction_count, last_compacted_at, pinned, title_manual, title_generated, created_at, updated_at "
              "FROM chats WHERE project_id IS NULL ORDER BY pinned DESC, updated_at DESC, id DESC;";
    } else if (projectId.has_value()) {
        sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, artifacts_enabled, md_summary_enabled, context_limit, last_prompt_tokens, last_completion_tokens, context_tokens_used, compacted_before_message_id, compaction_summary, compaction_count, last_compacted_at, pinned, title_manual, title_generated, created_at, updated_at "
              "FROM chats WHERE project_id=? ORDER BY pinned DESC, updated_at DESC, id DESC;";
    } else {
        sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, artifacts_enabled, md_summary_enabled, context_limit, last_prompt_tokens, last_completion_tokens, context_tokens_used, compacted_before_message_id, compaction_summary, compaction_count, last_compacted_at, pinned, title_manual, title_generated, created_at, updated_at "
              "FROM chats ORDER BY pinned DESC, updated_at DESC, id DESC;";
    }
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    if (projectId.has_value() && !onlyStandalone) {
        sqlite3_bind_int64(g.stmt, 1, *projectId);
    }
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        ChatRecord c;
        c.id = sqlite3_column_int64(g.stmt, 0);
        c.projectId = colOptInt64(g.stmt, 1);
        c.title = colText(g.stmt, 2);
        c.memoryModeOverride = colText(g.stmt, 3);
        c.reasoningEffort = colText(g.stmt, 4);
        c.webSearchEnabled = sqlite3_column_int(g.stmt, 5) != 0;
        c.agentModeEnabled = sqlite3_column_int(g.stmt, 6) != 0;
        c.executionMode = colText(g.stmt, 7);
        c.artifactsEnabledOverride = sqlite3_column_int(g.stmt, 8);
        c.mdSummaryEnabledOverride = sqlite3_column_int(g.stmt, 9);
        c.contextLimit = sqlite3_column_int(g.stmt, 10);
        c.lastPromptTokens = sqlite3_column_int(g.stmt, 11);
        c.lastCompletionTokens = sqlite3_column_int(g.stmt, 12);
        c.contextTokensUsed = sqlite3_column_int(g.stmt, 13);
        c.compactedBeforeMessageId = sqlite3_column_int64(g.stmt, 14);
        c.compactionSummary = colText(g.stmt, 15);
        c.compactionCount = sqlite3_column_int(g.stmt, 16);
        c.lastCompactedAt = colText(g.stmt, 17);
        c.pinned = sqlite3_column_int(g.stmt, 18) != 0;
        c.titleManual = sqlite3_column_int(g.stmt, 19) != 0;
        c.titleGenerated = sqlite3_column_int(g.stmt, 20) != 0;
        c.createdAt = colText(g.stmt, 21);
        c.updatedAt = colText(g.stmt, 22);
        out.append(c);
    }
    return out;
}

std::optional<ChatRecord> Database::getChat(int64_t chatId)
{
    StmtGuard g;
    const char* sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, artifacts_enabled, md_summary_enabled, context_limit, last_prompt_tokens, last_completion_tokens, context_tokens_used, compacted_before_message_id, compaction_summary, compaction_count, last_compacted_at, pinned, title_manual, title_generated, created_at, updated_at "
                      "FROM chats WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ChatRecord c;
    c.id = sqlite3_column_int64(g.stmt, 0);
    c.projectId = colOptInt64(g.stmt, 1);
    c.title = colText(g.stmt, 2);
    c.memoryModeOverride = colText(g.stmt, 3);
    c.reasoningEffort = colText(g.stmt, 4);
    c.webSearchEnabled = sqlite3_column_int(g.stmt, 5) != 0;
    c.agentModeEnabled = sqlite3_column_int(g.stmt, 6) != 0;
    c.executionMode = colText(g.stmt, 7);
    c.artifactsEnabledOverride = sqlite3_column_int(g.stmt, 8);
    c.mdSummaryEnabledOverride = sqlite3_column_int(g.stmt, 9);
    c.contextLimit = sqlite3_column_int(g.stmt, 10);
    c.lastPromptTokens = sqlite3_column_int(g.stmt, 11);
    c.lastCompletionTokens = sqlite3_column_int(g.stmt, 12);
    c.contextTokensUsed = sqlite3_column_int(g.stmt, 13);
    c.compactedBeforeMessageId = sqlite3_column_int64(g.stmt, 14);
    c.compactionSummary = colText(g.stmt, 15);
    c.compactionCount = sqlite3_column_int(g.stmt, 16);
    c.lastCompactedAt = colText(g.stmt, 17);
    c.pinned = sqlite3_column_int(g.stmt, 18) != 0;
    c.titleManual = sqlite3_column_int(g.stmt, 19) != 0;
    c.titleGenerated = sqlite3_column_int(g.stmt, 20) != 0;
    c.createdAt = colText(g.stmt, 21);
    c.updatedAt = colText(g.stmt, 22);
    return c;
}

int64_t Database::insertMessage(const MessageRecord& m)
{
    const QString now = m.createdAt.isEmpty() ? utcNowIso() : m.createdAt;
    const QString st = m.status.isEmpty() ? QStringLiteral("done") : m.status;
    StmtGuard g;
    const char* sql = "INSERT INTO messages(chat_id, role, content, reasoning_content, attachments_json, tool_calls_json, sources_json, segments_json, prompt_tokens, completion_tokens, tok_per_sec, elapsed_ms, status, created_at) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(g.stmt, 1, m.chatId);
    bindText(g.stmt, 2, m.role);
    bindText(g.stmt, 3, m.content);
    bindText(g.stmt, 4, m.reasoningContent);
    bindText(g.stmt, 5, m.attachmentsJson.isEmpty() ? QStringLiteral("[]") : m.attachmentsJson);
    bindText(g.stmt, 6, m.toolCallsJson.isEmpty() ? QStringLiteral("[]") : m.toolCallsJson);
    bindText(g.stmt, 7, m.sourcesJson.isEmpty() ? QStringLiteral("[]") : m.sourcesJson);
    bindText(g.stmt, 8, m.segmentsJson.isEmpty() ? QStringLiteral("[]") : m.segmentsJson);
    sqlite3_bind_int(g.stmt, 9, m.promptTokens);
    sqlite3_bind_int(g.stmt, 10, m.completionTokens);
    sqlite3_bind_double(g.stmt, 11, m.tokPerSec);
    sqlite3_bind_int64(g.stmt, 12, m.elapsedMs);
    bindText(g.stmt, 13, st);
    bindText(g.stmt, 14, now);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return 0;
    const int64_t id = sqlite3_last_insert_rowid(m_db);

    StmtGuard u;
    if (sqlite3_prepare_v2(m_db, "UPDATE chats SET updated_at=? WHERE id=?;", -1, &u.stmt, nullptr) == SQLITE_OK) {
        bindText(u.stmt, 1, now);
        sqlite3_bind_int64(u.stmt, 2, m.chatId);
        sqlite3_step(u.stmt);
    }
    return id;
}

bool Database::updateMessage(const MessageRecord& m)
{
    const QString st = m.status.isEmpty() ? QStringLiteral("done") : m.status;
    StmtGuard g;
    const char* sql = "UPDATE messages SET content=?, reasoning_content=?, attachments_json=?, tool_calls_json=?, sources_json=?, segments_json=?, prompt_tokens=?, completion_tokens=?, tok_per_sec=?, elapsed_ms=?, status=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, m.content);
    bindText(g.stmt, 2, m.reasoningContent);
    bindText(g.stmt, 3, m.attachmentsJson.isEmpty() ? QStringLiteral("[]") : m.attachmentsJson);
    bindText(g.stmt, 4, m.toolCallsJson.isEmpty() ? QStringLiteral("[]") : m.toolCallsJson);
    bindText(g.stmt, 5, m.sourcesJson.isEmpty() ? QStringLiteral("[]") : m.sourcesJson);
    bindText(g.stmt, 6, m.segmentsJson.isEmpty() ? QStringLiteral("[]") : m.segmentsJson);
    sqlite3_bind_int(g.stmt, 7, m.promptTokens);
    sqlite3_bind_int(g.stmt, 8, m.completionTokens);
    sqlite3_bind_double(g.stmt, 9, m.tokPerSec);
    sqlite3_bind_int64(g.stmt, 10, m.elapsedMs);
    bindText(g.stmt, 11, st);
    sqlite3_bind_int64(g.stmt, 12, m.id);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return false;

    if (m.chatId > 0) {
        StmtGuard u;
        if (sqlite3_prepare_v2(m_db, "UPDATE chats SET updated_at=? WHERE id=?;", -1, &u.stmt, nullptr) == SQLITE_OK) {
            bindText(u.stmt, 1, utcNowIso());
            sqlite3_bind_int64(u.stmt, 2, m.chatId);
            sqlite3_step(u.stmt);
        }
    }
    return true;
}

int Database::recoverInterruptedMessages()
{
    if (!m_db) return 0;

    // Collect any messages left in 'streaming' status (e.g. crash / force-quit / power loss)
    struct Orphan {
        int64_t id = 0;
        QString toolCallsJson;
    };
    QVector<Orphan> orphans;
    {
        StmtGuard g;
        const char* sql = "SELECT id, tool_calls_json FROM messages WHERE status='streaming';";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) == SQLITE_OK) {
            while (sqlite3_step(g.stmt) == SQLITE_ROW) {
                orphans.append({sqlite3_column_int64(g.stmt, 0), colText(g.stmt, 1)});
            }
        }
    }
    if (orphans.isEmpty()) return 0;

    for (const auto& o : orphans) {
        QString fixedTcJson = o.toolCallsJson;
        if (!fixedTcJson.isEmpty() && fixedTcJson != QStringLiteral("[]")) {
            const QJsonArray arr = QJsonDocument::fromJson(fixedTcJson.toUtf8()).array();
            QJsonArray next;
            bool modified = false;
            for (const auto& item : arr) {
                QJsonObject obj = item.toObject();
                const QString st = obj.value(QStringLiteral("status")).toString();
                if (st == QStringLiteral("running") || st == QStringLiteral("awaiting_approval")) {
                    obj.insert(QStringLiteral("status"), QStringLiteral("interrupted"));
                    obj.insert(QStringLiteral("summary"), QStringLiteral("Interrompido (recuperado após fechamento)"));
                    modified = true;
                }
                next.append(obj);
            }
            if (modified) {
                fixedTcJson = QString::fromUtf8(QJsonDocument(next).toJson(QJsonDocument::Compact));
            }
        }

        StmtGuard u;
        const char* upd = "UPDATE messages SET status='interrupted', tool_calls_json=? WHERE id=?;";
        if (sqlite3_prepare_v2(m_db, upd, -1, &u.stmt, nullptr) == SQLITE_OK) {
            bindText(u.stmt, 1, fixedTcJson.isEmpty() ? QStringLiteral("[]") : fixedTcJson);
            sqlite3_bind_int64(u.stmt, 2, o.id);
            sqlite3_step(u.stmt);
        }
    }
    return orphans.size();
}

bool Database::deleteMessagesAfter(int64_t chatId, int64_t messageId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM messages WHERE chat_id=? AND id>?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    sqlite3_bind_int64(g.stmt, 2, messageId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::deleteMessage(int64_t messageId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM messages WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, messageId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QVector<MessageRecord> Database::listMessages(int64_t chatId)
{
    QVector<MessageRecord> out;
    StmtGuard g;
    const char* sql = "SELECT id, chat_id, role, content, reasoning_content, attachments_json, tool_calls_json, sources_json, segments_json, prompt_tokens, completion_tokens, tok_per_sec, elapsed_ms, status, created_at "
                      "FROM messages WHERE chat_id=? ORDER BY id ASC;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        MessageRecord m;
        m.id = sqlite3_column_int64(g.stmt, 0);
        m.chatId = sqlite3_column_int64(g.stmt, 1);
        m.role = colText(g.stmt, 2);
        m.content = colText(g.stmt, 3);
        m.reasoningContent = colText(g.stmt, 4);
        m.attachmentsJson = colText(g.stmt, 5);
        m.toolCallsJson = colText(g.stmt, 6);
        m.sourcesJson = colText(g.stmt, 7);
        m.segmentsJson = colText(g.stmt, 8);
        m.promptTokens = sqlite3_column_int(g.stmt, 9);
        m.completionTokens = sqlite3_column_int(g.stmt, 10);
        m.tokPerSec = sqlite3_column_double(g.stmt, 11);
        m.elapsedMs = sqlite3_column_int64(g.stmt, 12);
        m.status = colText(g.stmt, 13);
        if (m.status.isEmpty()) m.status = QStringLiteral("done");
        m.createdAt = colText(g.stmt, 14);
        out.append(m);
    }
    return out;
}

int64_t Database::insertMemory(const MemoryRecord& m)
{
    const QString now = utcNowIso();
    StmtGuard g;
    const char* sql = "INSERT INTO memories(scope, project_id, title, content, pinned, source, created_at, updated_at) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    bindText(g.stmt, 1, m.scope == QStringLiteral("project") ? QStringLiteral("project") : QStringLiteral("global"));
    if (m.scope == QStringLiteral("project")) {
        bindOptInt64(g.stmt, 2, m.projectId);
    } else {
        sqlite3_bind_null(g.stmt, 2);
    }
    bindText(g.stmt, 3, m.title);
    bindText(g.stmt, 4, m.content);
    sqlite3_bind_int(g.stmt, 5, m.pinned ? 1 : 0);
    bindText(g.stmt, 6, m.source.isEmpty() ? QStringLiteral("user") : m.source);
    bindText(g.stmt, 7, now);
    bindText(g.stmt, 8, now);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(m_db);
}

bool Database::updateMemory(const MemoryRecord& m)
{
    StmtGuard g;
    const char* sql = "UPDATE memories SET title=?, content=?, pinned=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, m.title);
    bindText(g.stmt, 2, m.content);
    sqlite3_bind_int(g.stmt, 3, m.pinned ? 1 : 0);
    bindText(g.stmt, 4, utcNowIso());
    sqlite3_bind_int64(g.stmt, 5, m.id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::deleteMemory(int64_t memoryId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM memories WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, memoryId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QVector<MemoryRecord> Database::listMemories(const QString& scopeFilter,
                                             std::optional<int64_t> projectId,
                                             const QString& searchQuery)
{
    QVector<MemoryRecord> out;
    QString sql = QStringLiteral("SELECT id, scope, project_id, title, content, pinned, source, created_at, updated_at FROM memories WHERE 1=1 ");
    if (!scopeFilter.isEmpty()) {
        sql += QStringLiteral("AND scope = ? ");
    }
    if (projectId.has_value()) {
        sql += QStringLiteral("AND project_id = ? ");
    }
    if (!searchQuery.trimmed().isEmpty()) {
        sql += QStringLiteral("AND (title LIKE ? OR content LIKE ?) ");
    }
    sql += QStringLiteral("ORDER BY pinned DESC, updated_at DESC, id DESC;");

    StmtGuard g;
    const QByteArray sqlUtf8 = sql.toUtf8();
    if (sqlite3_prepare_v2(m_db, sqlUtf8.constData(), -1, &g.stmt, nullptr) != SQLITE_OK) return out;

    int idx = 1;
    if (!scopeFilter.isEmpty()) {
        bindText(g.stmt, idx++, scopeFilter);
    }
    if (projectId.has_value()) {
        sqlite3_bind_int64(g.stmt, idx++, *projectId);
    }
    if (!searchQuery.trimmed().isEmpty()) {
        const QString pattern = QStringLiteral("%") + searchQuery.trimmed() + QStringLiteral("%");
        bindText(g.stmt, idx++, pattern);
        bindText(g.stmt, idx++, pattern);
    }

    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        MemoryRecord m;
        m.id = sqlite3_column_int64(g.stmt, 0);
        m.scope = colText(g.stmt, 1);
        m.projectId = colOptInt64(g.stmt, 2);
        m.title = colText(g.stmt, 3);
        m.content = colText(g.stmt, 4);
        m.pinned = sqlite3_column_int(g.stmt, 5) != 0;
        m.source = colText(g.stmt, 6);
        m.createdAt = colText(g.stmt, 7);
        m.updatedAt = colText(g.stmt, 8);
        out.append(m);
    }
    return out;
}

int64_t Database::upsertServerProfile(const ServerProfileRecord& sp)
{
    StmtGuard g;
    if (sp.id > 0) {
        const char* sql = "UPDATE server_profiles SET name=?, is_remote=?, host=?, port=?, api_key=?, model_alias=?, model_path=?, prof_path=?, "
                          "max_context=?, kv_cache=?, ram_reserve_mib=?, vram_reserve_mib=?, ple_io=?, resident_experts=?, drafter=?, spec_tokens=?, "
                          "vision_mode=?, default_effort=?, extra_args=?, is_active=? WHERE id=?;";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
        bindText(g.stmt, 1, sp.name);
        sqlite3_bind_int(g.stmt, 2, sp.isRemote ? 1 : 0);
        bindText(g.stmt, 3, sp.host);
        sqlite3_bind_int(g.stmt, 4, sp.port);
        bindText(g.stmt, 5, sp.apiKey);
        bindText(g.stmt, 6, sp.modelAlias);
        bindText(g.stmt, 7, sp.modelPath);
        bindText(g.stmt, 8, sp.profPath);
        sqlite3_bind_int(g.stmt, 9, sp.maxContext);
        bindText(g.stmt, 10, sp.kvCache);
        sqlite3_bind_int(g.stmt, 11, sp.ramReserveMiB);
        sqlite3_bind_int(g.stmt, 12, sp.vramReserveMiB);
        bindText(g.stmt, 13, sp.pleIo);
        sqlite3_bind_int(g.stmt, 14, sp.residentExperts ? 1 : 0);
        bindText(g.stmt, 15, sp.drafter);
        sqlite3_bind_int(g.stmt, 16, sp.specTokens);
        bindText(g.stmt, 17, sp.visionMode);
        bindText(g.stmt, 18, sp.defaultEffort);
        bindText(g.stmt, 19, sp.extraArgs);
        sqlite3_bind_int(g.stmt, 20, sp.isActive ? 1 : 0);
        sqlite3_bind_int64(g.stmt, 21, sp.id);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) return 0;
        return sp.id;
    }

    const char* sql = "INSERT INTO server_profiles(name, is_remote, host, port, api_key, model_alias, model_path, prof_path, "
                      "max_context, kv_cache, ram_reserve_mib, vram_reserve_mib, ple_io, resident_experts, drafter, spec_tokens, "
                      "vision_mode, default_effort, extra_args, is_active) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                      "ON CONFLICT(name) DO UPDATE SET is_remote=excluded.is_remote, host=excluded.host, port=excluded.port, "
                      "api_key=excluded.api_key, model_alias=excluded.model_alias, model_path=excluded.model_path, prof_path=excluded.prof_path, "
                      "max_context=excluded.max_context, kv_cache=excluded.kv_cache, ram_reserve_mib=excluded.ram_reserve_mib, "
                      "vram_reserve_mib=excluded.vram_reserve_mib, ple_io=excluded.ple_io, resident_experts=excluded.resident_experts, "
                      "drafter=excluded.drafter, spec_tokens=excluded.spec_tokens, vision_mode=excluded.vision_mode, "
                      "default_effort=excluded.default_effort, extra_args=excluded.extra_args;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    bindText(g.stmt, 1, sp.name);
    sqlite3_bind_int(g.stmt, 2, sp.isRemote ? 1 : 0);
    bindText(g.stmt, 3, sp.host);
    sqlite3_bind_int(g.stmt, 4, sp.port);
    bindText(g.stmt, 5, sp.apiKey);
    bindText(g.stmt, 6, sp.modelAlias);
    bindText(g.stmt, 7, sp.modelPath);
    bindText(g.stmt, 8, sp.profPath);
    sqlite3_bind_int(g.stmt, 9, sp.maxContext);
    bindText(g.stmt, 10, sp.kvCache);
    sqlite3_bind_int(g.stmt, 11, sp.ramReserveMiB);
    sqlite3_bind_int(g.stmt, 12, sp.vramReserveMiB);
    bindText(g.stmt, 13, sp.pleIo);
    sqlite3_bind_int(g.stmt, 14, sp.residentExperts ? 1 : 0);
    bindText(g.stmt, 15, sp.drafter);
    sqlite3_bind_int(g.stmt, 16, sp.specTokens);
    bindText(g.stmt, 17, sp.visionMode);
    bindText(g.stmt, 18, sp.defaultEffort);
    bindText(g.stmt, 19, sp.extraArgs);
    sqlite3_bind_int(g.stmt, 20, sp.isActive ? 1 : 0);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(m_db);
}

bool Database::deleteServerProfile(int64_t id)
{
    StmtGuard g;
    const char* sql = "DELETE FROM server_profiles WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::setActiveServerProfile(int64_t id)
{
    if (!execSimple("BEGIN IMMEDIATE;")) return false;
    if (!execSimple("UPDATE server_profiles SET is_active=0;")) {
        execSimple("ROLLBACK;");
        return false;
    }
    StmtGuard g;
    if (sqlite3_prepare_v2(m_db, "UPDATE server_profiles SET is_active=1 WHERE id=?;", -1, &g.stmt, nullptr) != SQLITE_OK) {
        execSimple("ROLLBACK;");
        return false;
    }
    sqlite3_bind_int64(g.stmt, 1, id);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) {
        execSimple("ROLLBACK;");
        return false;
    }
    return execSimple("COMMIT;");
}

QVector<ServerProfileRecord> Database::listServerProfiles()
{
    QVector<ServerProfileRecord> out;
    StmtGuard g;
    const char* sql = "SELECT id, name, is_remote, host, port, api_key, model_alias, model_path, prof_path, "
                      "max_context, kv_cache, ram_reserve_mib, vram_reserve_mib, ple_io, resident_experts, drafter, spec_tokens, "
                      "vision_mode, default_effort, extra_args, is_active FROM server_profiles ORDER BY id ASC;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        ServerProfileRecord sp;
        sp.id = sqlite3_column_int64(g.stmt, 0);
        sp.name = colText(g.stmt, 1);
        sp.isRemote = sqlite3_column_int(g.stmt, 2) != 0;
        sp.host = colText(g.stmt, 3);
        sp.port = sqlite3_column_int(g.stmt, 4);
        sp.apiKey = colText(g.stmt, 5);
        sp.modelAlias = colText(g.stmt, 6);
        sp.modelPath = colText(g.stmt, 7);
        sp.profPath = colText(g.stmt, 8);
        sp.maxContext = sqlite3_column_int(g.stmt, 9);
        sp.kvCache = colText(g.stmt, 10);
        sp.ramReserveMiB = sqlite3_column_int(g.stmt, 11);
        sp.vramReserveMiB = sqlite3_column_int(g.stmt, 12);
        sp.pleIo = colText(g.stmt, 13);
        sp.residentExperts = sqlite3_column_int(g.stmt, 14) != 0;
        sp.drafter = colText(g.stmt, 15);
        sp.specTokens = sqlite3_column_int(g.stmt, 16);
        sp.visionMode = colText(g.stmt, 17);
        sp.defaultEffort = colText(g.stmt, 18);
        sp.extraArgs = colText(g.stmt, 19);
        sp.isActive = sqlite3_column_int(g.stmt, 20) != 0;
        out.append(sp);
    }
    return out;
}

std::optional<ServerProfileRecord> Database::getActiveServerProfile()
{
    const auto list = listServerProfiles();
    for (const auto& sp : list) {
        if (sp.isActive) return sp;
    }
    if (!list.isEmpty()) return list.first();
    return std::nullopt;
}

bool Database::createArtifact(const ArtifactRecord& a, const QString& initialContent, const QString& summary)
{
    const QString now = utcNowIso();
    if (!execSimple("BEGIN IMMEDIATE;")) return false;

    {
        StmtGuard g;
        const char* sql = "INSERT INTO artifacts(id, chat_id, project_id, title, kind, language, file_path, is_session_summary, current_version, created_at, updated_at) "
                          "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSimple("ROLLBACK;");
            return false;
        }
        bindText(g.stmt, 1, a.id);
        sqlite3_bind_int64(g.stmt, 2, a.chatId);
        bindOptInt64(g.stmt, 3, a.projectId);
        bindText(g.stmt, 4, a.title);
        bindText(g.stmt, 5, a.kind.isEmpty() ? QStringLiteral("code") : a.kind);
        bindText(g.stmt, 6, a.language);
        bindText(g.stmt, 7, a.filePath);
        sqlite3_bind_int(g.stmt, 8, a.isSessionSummary ? 1 : 0);
        sqlite3_bind_int(g.stmt, 9, 1);
        bindText(g.stmt, 10, now);
        bindText(g.stmt, 11, now);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
            execSimple("ROLLBACK;");
            return false;
        }
    }

    {
        StmtGuard g;
        const char* sql = "INSERT INTO artifact_versions(artifact_id, version, content, summary, created_at) "
                          "VALUES(?, ?, ?, ?, ?);";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSimple("ROLLBACK;");
            return false;
        }
        bindText(g.stmt, 1, a.id);
        sqlite3_bind_int(g.stmt, 2, 1);
        bindText(g.stmt, 3, initialContent);
        bindText(g.stmt, 4, summary);
        bindText(g.stmt, 5, now);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
            execSimple("ROLLBACK;");
            return false;
        }
    }

    return execSimple("COMMIT;");
}

bool Database::addArtifactVersion(const QString& artifactId, int version, const QString& content, const QString& summary,
                                  const QString& newTitle, const QString& newKind, const QString& newLang)
{
    const QString now = utcNowIso();
    if (!execSimple("BEGIN IMMEDIATE;")) return false;

    {
        StmtGuard g;
        const char* sql = "INSERT INTO artifact_versions(artifact_id, version, content, summary, created_at) "
                          "VALUES(?, ?, ?, ?, ?);";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSimple("ROLLBACK;");
            return false;
        }
        bindText(g.stmt, 1, artifactId);
        sqlite3_bind_int(g.stmt, 2, version);
        bindText(g.stmt, 3, content);
        bindText(g.stmt, 4, summary);
        bindText(g.stmt, 5, now);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
            execSimple("ROLLBACK;");
            return false;
        }
    }

    {
        StmtGuard g;
        const char* sql = "UPDATE artifacts SET current_version=?, updated_at=?, "
                          "title=CASE WHEN ?!='' THEN ? ELSE title END, "
                          "kind=CASE WHEN ?!='' THEN ? ELSE kind END, "
                          "language=CASE WHEN ?!='' THEN ? ELSE language END "
                          "WHERE id=?;";
        if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) {
            execSimple("ROLLBACK;");
            return false;
        }
        sqlite3_bind_int(g.stmt, 1, version);
        bindText(g.stmt, 2, now);
        bindText(g.stmt, 3, newTitle);
        bindText(g.stmt, 4, newTitle);
        bindText(g.stmt, 5, newKind);
        bindText(g.stmt, 6, newKind);
        bindText(g.stmt, 7, newLang);
        bindText(g.stmt, 8, newLang);
        bindText(g.stmt, 9, artifactId);
        if (sqlite3_step(g.stmt) != SQLITE_DONE) {
            m_lastError = QString::fromUtf8(sqlite3_errmsg(m_db));
            execSimple("ROLLBACK;");
            return false;
        }
    }

    return execSimple("COMMIT;");
}

bool Database::updateArtifactFileLink(const QString& artifactId, const QString& filePath, bool isSessionSummary)
{
    StmtGuard g;
    const char* sql = "UPDATE artifacts SET file_path=?, is_session_summary=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, filePath);
    sqlite3_bind_int(g.stmt, 2, isSessionSummary ? 1 : 0);
    bindText(g.stmt, 3, utcNowIso());
    bindText(g.stmt, 4, artifactId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::renameArtifact(const QString& artifactId, const QString& newTitle)
{
    StmtGuard g;
    const char* sql = "UPDATE artifacts SET title=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, newTitle.trimmed());
    bindText(g.stmt, 2, utcNowIso());
    bindText(g.stmt, 3, artifactId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::deleteArtifact(const QString& artifactId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM artifacts WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, artifactId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QVector<ArtifactRecord> Database::listArtifactsForChat(int64_t chatId)
{
    QVector<ArtifactRecord> out;
    StmtGuard g;
    const char* sql = "SELECT id, chat_id, project_id, title, kind, language, file_path, is_session_summary, current_version, created_at, updated_at "
                      "FROM artifacts WHERE chat_id=? ORDER BY updated_at DESC, rowid DESC;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        ArtifactRecord a;
        a.id = colText(g.stmt, 0);
        a.chatId = sqlite3_column_int64(g.stmt, 1);
        a.projectId = colOptInt64(g.stmt, 2);
        a.title = colText(g.stmt, 3);
        a.kind = colText(g.stmt, 4);
        a.language = colText(g.stmt, 5);
        a.filePath = colText(g.stmt, 6);
        a.isSessionSummary = sqlite3_column_int(g.stmt, 7) != 0;
        a.currentVersion = sqlite3_column_int(g.stmt, 8);
        a.createdAt = colText(g.stmt, 9);
        a.updatedAt = colText(g.stmt, 10);
        out.append(a);
    }
    return out;
}

QVector<ArtifactRecord> Database::listArtifactsForProject(int64_t projectId)
{
    QVector<ArtifactRecord> out;
    StmtGuard g;
    const char* sql = "SELECT id, chat_id, project_id, title, kind, language, file_path, is_session_summary, current_version, created_at, updated_at "
                      "FROM artifacts WHERE project_id=? ORDER BY updated_at DESC, rowid DESC;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    sqlite3_bind_int64(g.stmt, 1, projectId);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        ArtifactRecord a;
        a.id = colText(g.stmt, 0);
        a.chatId = sqlite3_column_int64(g.stmt, 1);
        a.projectId = colOptInt64(g.stmt, 2);
        a.title = colText(g.stmt, 3);
        a.kind = colText(g.stmt, 4);
        a.language = colText(g.stmt, 5);
        a.filePath = colText(g.stmt, 6);
        a.isSessionSummary = sqlite3_column_int(g.stmt, 7) != 0;
        a.currentVersion = sqlite3_column_int(g.stmt, 8);
        a.createdAt = colText(g.stmt, 9);
        a.updatedAt = colText(g.stmt, 10);
        out.append(a);
    }
    return out;
}

std::optional<ArtifactRecord> Database::getArtifact(const QString& artifactId)
{
    StmtGuard g;
    const char* sql = "SELECT id, chat_id, project_id, title, kind, language, file_path, is_session_summary, current_version, created_at, updated_at "
                      "FROM artifacts WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    bindText(g.stmt, 1, artifactId);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ArtifactRecord a;
    a.id = colText(g.stmt, 0);
    a.chatId = sqlite3_column_int64(g.stmt, 1);
    a.projectId = colOptInt64(g.stmt, 2);
    a.title = colText(g.stmt, 3);
    a.kind = colText(g.stmt, 4);
    a.language = colText(g.stmt, 5);
    a.filePath = colText(g.stmt, 6);
    a.isSessionSummary = sqlite3_column_int(g.stmt, 7) != 0;
    a.currentVersion = sqlite3_column_int(g.stmt, 8);
    a.createdAt = colText(g.stmt, 9);
    a.updatedAt = colText(g.stmt, 10);
    return a;
}

std::optional<ArtifactRecord> Database::findArtifactByFilePath(int64_t chatId, const QString& filePath)
{
    if (chatId <= 0 || filePath.trimmed().isEmpty()) return std::nullopt;
    StmtGuard g;
    const char* sql = "SELECT id, chat_id, project_id, title, kind, language, file_path, is_session_summary, current_version, created_at, updated_at "
                      "FROM artifacts WHERE chat_id=? AND file_path=? ORDER BY updated_at DESC LIMIT 1;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    bindText(g.stmt, 2, filePath);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ArtifactRecord a;
    a.id = colText(g.stmt, 0);
    a.chatId = sqlite3_column_int64(g.stmt, 1);
    a.projectId = colOptInt64(g.stmt, 2);
    a.title = colText(g.stmt, 3);
    a.kind = colText(g.stmt, 4);
    a.language = colText(g.stmt, 5);
    a.filePath = colText(g.stmt, 6);
    a.isSessionSummary = sqlite3_column_int(g.stmt, 7) != 0;
    a.currentVersion = sqlite3_column_int(g.stmt, 8);
    a.createdAt = colText(g.stmt, 9);
    a.updatedAt = colText(g.stmt, 10);
    return a;
}

std::optional<ArtifactRecord> Database::findSessionSummaryArtifact(int64_t chatId)
{
    if (chatId <= 0) return std::nullopt;
    StmtGuard g;
    const char* sql = "SELECT id, chat_id, project_id, title, kind, language, file_path, is_session_summary, current_version, created_at, updated_at "
                      "FROM artifacts WHERE chat_id=? AND is_session_summary=1 ORDER BY updated_at DESC LIMIT 1;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ArtifactRecord a;
    a.id = colText(g.stmt, 0);
    a.chatId = sqlite3_column_int64(g.stmt, 1);
    a.projectId = colOptInt64(g.stmt, 2);
    a.title = colText(g.stmt, 3);
    a.kind = colText(g.stmt, 4);
    a.language = colText(g.stmt, 5);
    a.filePath = colText(g.stmt, 6);
    a.isSessionSummary = sqlite3_column_int(g.stmt, 7) != 0;
    a.currentVersion = sqlite3_column_int(g.stmt, 8);
    a.createdAt = colText(g.stmt, 9);
    a.updatedAt = colText(g.stmt, 10);
    return a;
}

QVector<ArtifactVersionRecord> Database::listArtifactVersions(const QString& artifactId)
{
    QVector<ArtifactVersionRecord> out;
    StmtGuard g;
    const char* sql = "SELECT id, artifact_id, version, content, summary, created_at "
                      "FROM artifact_versions WHERE artifact_id=? ORDER BY version ASC;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return out;
    bindText(g.stmt, 1, artifactId);
    while (sqlite3_step(g.stmt) == SQLITE_ROW) {
        ArtifactVersionRecord v;
        v.id = sqlite3_column_int64(g.stmt, 0);
        v.artifactId = colText(g.stmt, 1);
        v.version = sqlite3_column_int(g.stmt, 2);
        v.content = colText(g.stmt, 3);
        v.summary = colText(g.stmt, 4);
        v.createdAt = colText(g.stmt, 5);
        out.append(v);
    }
    return out;
}

std::optional<ArtifactVersionRecord> Database::getArtifactVersion(const QString& artifactId, int version)
{
    StmtGuard g;
    const char* sql = "SELECT id, artifact_id, version, content, summary, created_at "
                      "FROM artifact_versions WHERE artifact_id=? AND version=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    bindText(g.stmt, 1, artifactId);
    sqlite3_bind_int(g.stmt, 2, version);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ArtifactVersionRecord v;
    v.id = sqlite3_column_int64(g.stmt, 0);
    v.artifactId = colText(g.stmt, 1);
    v.version = sqlite3_column_int(g.stmt, 2);
    v.content = colText(g.stmt, 3);
    v.summary = colText(g.stmt, 4);
    v.createdAt = colText(g.stmt, 5);
    return v;
}

bool Database::saveChatActivity(const ChatActivityRecord& rec)
{
    if (rec.chatId <= 0) return false;
    StmtGuard g;
    const char* sql = "INSERT INTO chat_activities(chat_id, files_json, timeline_json, updated_at) "
                      "VALUES(?, ?, ?, ?) "
                      "ON CONFLICT(chat_id) DO UPDATE SET files_json=excluded.files_json, "
                      "timeline_json=excluded.timeline_json, updated_at=excluded.updated_at;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, rec.chatId);
    bindText(g.stmt, 2, rec.filesJson.isEmpty() ? QStringLiteral("[]") : rec.filesJson);
    bindText(g.stmt, 3, rec.timelineJson.isEmpty() ? QStringLiteral("[]") : rec.timelineJson);
    bindText(g.stmt, 4, utcNowIso());
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

std::optional<ChatActivityRecord> Database::getChatActivity(int64_t chatId)
{
    StmtGuard g;
    const char* sql = "SELECT chat_id, files_json, timeline_json, updated_at FROM chat_activities WHERE chat_id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    if (sqlite3_step(g.stmt) != SQLITE_ROW) return std::nullopt;
    ChatActivityRecord r;
    r.chatId = sqlite3_column_int64(g.stmt, 0);
    r.filesJson = colText(g.stmt, 1);
    r.timelineJson = colText(g.stmt, 2);
    r.updatedAt = colText(g.stmt, 3);
    return r;
}

bool Database::clearChatActivity(int64_t chatId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM chat_activities WHERE chat_id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::backupToFile(const QString& destPath)
{
    if (!m_db) return false;
    QDir().mkpath(QFileInfo(destPath).absolutePath());
    sqlite3* destDb = nullptr;
    const QByteArray utf8 = destPath.toUtf8();
    if (sqlite3_open(utf8.constData(), &destDb) != SQLITE_OK) {
        if (destDb) sqlite3_close(destDb);
        return false;
    }
    sqlite3_backup* bkp = sqlite3_backup_init(destDb, "main", m_db, "main");
    bool ok = false;
    if (bkp) {
        sqlite3_backup_step(bkp, -1);
        sqlite3_backup_finish(bkp);
        ok = (sqlite3_errcode(destDb) == SQLITE_OK);
    }
    sqlite3_close(destDb);
    return ok;
}

} // namespace dfdx
