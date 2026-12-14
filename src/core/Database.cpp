#include "core/Database.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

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
    execSimple("PRAGMA journal_mode = WAL;");
    execSimple("PRAGMA synchronous = NORMAL;");
    execSimple("PRAGMA foreign_keys = ON;");
    execSimple("PRAGMA cache_size = -2000;"); // Cap SQLite page cache to ~2 MiB

    return initSchema();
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
            context_limit INTEGER NOT NULL DEFAULT 262144,
            pinned INTEGER NOT NULL DEFAULT 0,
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
            prompt_tokens INTEGER NOT NULL DEFAULT 0,
            completion_tokens INTEGER NOT NULL DEFAULT 0,
            tok_per_sec REAL NOT NULL DEFAULT 0.0,
            elapsed_ms INTEGER NOT NULL DEFAULT 0,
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
    )SQL";

    if (!execSimple(ddl)) {
        return false;
    }
    // Non-destructive migrations for existing DBs
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN execution_mode TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE chats ADD COLUMN pinned INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE projects ADD COLUMN instructions TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE projects ADD COLUMN context_files_json TEXT NOT NULL DEFAULT '[]';", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "ALTER TABLE projects ADD COLUMN default_execution_mode TEXT NOT NULL DEFAULT '';", nullptr, nullptr, nullptr);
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
    const char* sql = "INSERT INTO chats(project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, context_limit, pinned, created_at, updated_at) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    bindOptInt64(g.stmt, 1, c.projectId);
    bindText(g.stmt, 2, c.title.isEmpty() ? QStringLiteral("Novo Chat") : c.title);
    bindText(g.stmt, 3, c.memoryModeOverride);
    bindText(g.stmt, 4, c.reasoningEffort.isEmpty() ? QStringLiteral("high") : c.reasoningEffort);
    sqlite3_bind_int(g.stmt, 5, c.webSearchEnabled ? 1 : 0);
    sqlite3_bind_int(g.stmt, 6, c.agentModeEnabled ? 1 : 0);
    bindText(g.stmt, 7, c.executionMode);
    sqlite3_bind_int(g.stmt, 8, c.contextLimit > 0 ? c.contextLimit : 262144);
    sqlite3_bind_int(g.stmt, 9, c.pinned ? 1 : 0);
    bindText(g.stmt, 10, now);
    bindText(g.stmt, 11, now);
    if (sqlite3_step(g.stmt) != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(m_db);
}

bool Database::updateChat(const ChatRecord& c)
{
    StmtGuard g;
    const char* sql = "UPDATE chats SET project_id=?, title=?, memory_mode_override=?, reasoning_effort=?, web_search_enabled=?, agent_mode_enabled=?, execution_mode=?, context_limit=?, pinned=?, updated_at=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindOptInt64(g.stmt, 1, c.projectId);
    bindText(g.stmt, 2, c.title);
    bindText(g.stmt, 3, c.memoryModeOverride);
    bindText(g.stmt, 4, c.reasoningEffort);
    sqlite3_bind_int(g.stmt, 5, c.webSearchEnabled ? 1 : 0);
    sqlite3_bind_int(g.stmt, 6, c.agentModeEnabled ? 1 : 0);
    bindText(g.stmt, 7, c.executionMode);
    sqlite3_bind_int(g.stmt, 8, c.contextLimit);
    sqlite3_bind_int(g.stmt, 9, c.pinned ? 1 : 0);
    bindText(g.stmt, 10, utcNowIso());
    sqlite3_bind_int64(g.stmt, 11, c.id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

bool Database::deleteChat(int64_t chatId)
{
    StmtGuard g;
    const char* sql = "DELETE FROM chats WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(g.stmt, 1, chatId);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
}

QVector<ChatRecord> Database::listChats(std::optional<int64_t> projectId, bool onlyStandalone)
{
    QVector<ChatRecord> out;
    StmtGuard g;
    const char* sql = nullptr;
    if (onlyStandalone) {
        sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, context_limit, pinned, created_at, updated_at "
              "FROM chats WHERE project_id IS NULL ORDER BY pinned DESC, updated_at DESC, id DESC;";
    } else if (projectId.has_value()) {
        sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, context_limit, pinned, created_at, updated_at "
              "FROM chats WHERE project_id=? ORDER BY pinned DESC, updated_at DESC, id DESC;";
    } else {
        sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, context_limit, pinned, created_at, updated_at "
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
        c.contextLimit = sqlite3_column_int(g.stmt, 8);
        c.pinned = sqlite3_column_int(g.stmt, 9) != 0;
        c.createdAt = colText(g.stmt, 10);
        c.updatedAt = colText(g.stmt, 11);
        out.append(c);
    }
    return out;
}

std::optional<ChatRecord> Database::getChat(int64_t chatId)
{
    StmtGuard g;
    const char* sql = "SELECT id, project_id, title, memory_mode_override, reasoning_effort, web_search_enabled, agent_mode_enabled, execution_mode, context_limit, pinned, created_at, updated_at "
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
    c.contextLimit = sqlite3_column_int(g.stmt, 8);
    c.pinned = sqlite3_column_int(g.stmt, 9) != 0;
    c.createdAt = colText(g.stmt, 10);
    c.updatedAt = colText(g.stmt, 11);
    return c;
}

int64_t Database::insertMessage(const MessageRecord& m)
{
    const QString now = m.createdAt.isEmpty() ? utcNowIso() : m.createdAt;
    StmtGuard g;
    const char* sql = "INSERT INTO messages(chat_id, role, content, reasoning_content, attachments_json, tool_calls_json, sources_json, prompt_tokens, completion_tokens, tok_per_sec, elapsed_ms, created_at) "
                      "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return 0;
    sqlite3_bind_int64(g.stmt, 1, m.chatId);
    bindText(g.stmt, 2, m.role);
    bindText(g.stmt, 3, m.content);
    bindText(g.stmt, 4, m.reasoningContent);
    bindText(g.stmt, 5, m.attachmentsJson.isEmpty() ? QStringLiteral("[]") : m.attachmentsJson);
    bindText(g.stmt, 6, m.toolCallsJson.isEmpty() ? QStringLiteral("[]") : m.toolCallsJson);
    bindText(g.stmt, 7, m.sourcesJson.isEmpty() ? QStringLiteral("[]") : m.sourcesJson);
    sqlite3_bind_int(g.stmt, 8, m.promptTokens);
    sqlite3_bind_int(g.stmt, 9, m.completionTokens);
    sqlite3_bind_double(g.stmt, 10, m.tokPerSec);
    sqlite3_bind_int64(g.stmt, 11, m.elapsedMs);
    bindText(g.stmt, 12, now);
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
    StmtGuard g;
    const char* sql = "UPDATE messages SET content=?, reasoning_content=?, attachments_json=?, tool_calls_json=?, sources_json=?, prompt_tokens=?, completion_tokens=?, tok_per_sec=?, elapsed_ms=? WHERE id=?;";
    if (sqlite3_prepare_v2(m_db, sql, -1, &g.stmt, nullptr) != SQLITE_OK) return false;
    bindText(g.stmt, 1, m.content);
    bindText(g.stmt, 2, m.reasoningContent);
    bindText(g.stmt, 3, m.attachmentsJson.isEmpty() ? QStringLiteral("[]") : m.attachmentsJson);
    bindText(g.stmt, 4, m.toolCallsJson.isEmpty() ? QStringLiteral("[]") : m.toolCallsJson);
    bindText(g.stmt, 5, m.sourcesJson.isEmpty() ? QStringLiteral("[]") : m.sourcesJson);
    sqlite3_bind_int(g.stmt, 6, m.promptTokens);
    sqlite3_bind_int(g.stmt, 7, m.completionTokens);
    sqlite3_bind_double(g.stmt, 8, m.tokPerSec);
    sqlite3_bind_int64(g.stmt, 9, m.elapsedMs);
    sqlite3_bind_int64(g.stmt, 10, m.id);
    return sqlite3_step(g.stmt) == SQLITE_DONE;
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
    const char* sql = "SELECT id, chat_id, role, content, reasoning_content, attachments_json, tool_calls_json, sources_json, prompt_tokens, completion_tokens, tok_per_sec, elapsed_ms, created_at "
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
        m.promptTokens = sqlite3_column_int(g.stmt, 8);
        m.completionTokens = sqlite3_column_int(g.stmt, 9);
        m.tokPerSec = sqlite3_column_double(g.stmt, 10);
        m.elapsedMs = sqlite3_column_int64(g.stmt, 11);
        m.createdAt = colText(g.stmt, 12);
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
