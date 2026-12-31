// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/MemoryManager.h"
#include "core/MarkdownExporter.h"

#include <QDateTime>
#include <QVariantMap>

namespace dfdx {

MemoryManager::MemoryManager(AppSettings* settings, Database* db, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
{
    refresh();
}

QVector<MemoryRecord> MemoryManager::effectiveMemories(MemoryMode mode, std::optional<int64_t> projectId) const
{
    QVector<MemoryRecord> out;
    if (mode == MemoryMode::Off) {
        return out;
    }
    if (mode == MemoryMode::ProjectOnly) {
        if (!projectId.has_value() || *projectId <= 0) {
            return out; // Strictly zero leakage
        }
        return m_db->listMemories(QStringLiteral("project"), projectId);
    }
    if (mode == MemoryMode::GlobalOnly) {
        return m_db->listMemories(QStringLiteral("global"), std::nullopt);
    }
    // GlobalAndProject
    if (projectId.has_value() && *projectId > 0) {
        out.append(m_db->listMemories(QStringLiteral("project"), projectId));
    }
    out.append(m_db->listMemories(QStringLiteral("global"), std::nullopt));
    return out;
}

QString MemoryManager::formatPromptBlock(MemoryMode mode, std::optional<int64_t> projectId) const
{
    const auto list = effectiveMemories(mode, projectId);
    if (list.isEmpty()) return QString();

    QString out = QStringLiteral("\n\n[Memórias Persistentes Ativas (%1)]:\n").arg(memoryModeToString(mode));
    int count = 0;
    for (const auto& m : list) {
        if (++count > 40) break;
        const QString tag = (m.scope == QStringLiteral("project")) ? QStringLiteral("Projeto") : QStringLiteral("Global");
        out += QStringLiteral("- [%1%2] %3: %4\n")
                   .arg(tag, m.pinned ? QStringLiteral(" ★") : QString(), m.title, m.content);
    }
    return out;
}

void MemoryManager::refresh(const QString& scopeFilter, qint64 projectId, const QString& searchQuery)
{
    m_lastScopeFilter = scopeFilter;
    m_lastProjectId = projectId;
    m_lastSearchQuery = searchQuery;

    std::optional<int64_t> pid;
    if (projectId > 0) pid = projectId;

    const auto list = m_db->listMemories(scopeFilter, pid, searchQuery);
    m_memories.clear();
    for (const auto& m : list) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), static_cast<qint64>(m.id));
        map.insert(QStringLiteral("scope"), m.scope);
        map.insert(QStringLiteral("projectId"), static_cast<qint64>(m.projectId.value_or(0)));
        map.insert(QStringLiteral("title"), m.title);
        map.insert(QStringLiteral("content"), m.content);
        map.insert(QStringLiteral("pinned"), m.pinned);
        map.insert(QStringLiteral("source"), m.source);
        map.insert(QStringLiteral("updatedAt"), m.updatedAt);
        m_memories.append(map);
    }
    emit memoriesChanged();
}

qint64 MemoryManager::addMemory(const QString& scope,
                                qint64 projectId,
                                const QString& title,
                                const QString& content,
                                bool pinned,
                                const QString& source)
{
    MemoryRecord rec;
    const bool isProject = (scope == QStringLiteral("project") && projectId > 0);
    rec.scope = isProject ? QStringLiteral("project") : QStringLiteral("global");
    if (isProject) rec.projectId = projectId;
    rec.title = title.trimmed().isEmpty() ? QStringLiteral("Nota") : title.trimmed();
    rec.content = content.trimmed();
    rec.pinned = pinned;
    rec.source = source.isEmpty() ? QStringLiteral("user") : source;
    if (rec.content.isEmpty()) return 0;

    const int64_t id = m_db->insertMemory(rec);
    if (id > 0) {
        exportProjectOrGlobal(rec.scope, rec.projectId);
        if (isProject) {
            const auto pOpt = m_db->getProject(projectId);
            const QString pName = pOpt ? pOpt->name : QString::number(projectId);
            m_lastSavedNotice = QStringLiteral("Memória salva no Projeto %1: \"%2\"").arg(pName, rec.title);
        } else {
            m_lastSavedNotice = QStringLiteral("Memória salva na Memória Global: \"%1\"").arg(rec.title);
        }
        emit lastSavedNoticeChanged();
        refresh(m_lastScopeFilter, m_lastProjectId, m_lastSearchQuery);
    }
    return id;
}

qint64 MemoryManager::upsertChatCheckpoint(const QString& scope,
                                           std::optional<int64_t> projectId,
                                           int64_t chatId,
                                           const QString& chatTitle,
                                           const QString& summaryContent)
{
    const QString trimmedSummary = summaryContent.trimmed();
    if (trimmedSummary.isEmpty() || chatId <= 0) return 0;

    const bool isProject = (scope == QStringLiteral("project") && projectId.has_value() && *projectId > 0);
    const QString normScope = isProject ? QStringLiteral("project") : QStringLiteral("global");
    const std::optional<int64_t> normPid = isProject ? projectId : std::nullopt;
    const QString sourceTag = QStringLiteral("compaction:%1").arg(chatId);
    const QString cleanTitle = chatTitle.trimmed().isEmpty()
        ? QStringLiteral("Chat #%1").arg(chatId)
        : chatTitle.trimmed().left(80);
    const QString title = QStringLiteral("[Checkpoint de Sessão — %1]").arg(cleanTitle);
    const QString stampedContent = QStringLiteral("[%1 UTC]\n%2")
        .arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-dd HH:mm")),
             trimmedSummary.left(6000));

    // Deduplicate by chat_id source tag within scope
    const auto existing = m_db->listMemories(normScope, normPid);
    for (auto m : existing) {
        if (m.source == sourceTag) {
            m.title = title;
            m.content = stampedContent;
            if (m_db->updateMemory(m)) {
                exportProjectOrGlobal(normScope, normPid);
                if (isProject) {
                    const auto pOpt = m_db->getProject(*normPid);
                    const QString pName = pOpt ? pOpt->name : QString::number(*normPid);
                    m_lastSavedNotice = QStringLiteral("Checkpoint atualizado na Memória do Projeto %1: \"%2\"").arg(pName, title);
                } else {
                    m_lastSavedNotice = QStringLiteral("Checkpoint atualizado na Memória Global: \"%1\"").arg(title);
                }
                emit lastSavedNoticeChanged();
                refresh(m_lastScopeFilter, m_lastProjectId, m_lastSearchQuery);
                return m.id;
            }
            return 0;
        }
    }

    MemoryRecord rec;
    rec.scope = normScope;
    rec.projectId = normPid;
    rec.title = title;
    rec.content = stampedContent;
    rec.pinned = false;
    rec.source = sourceTag;

    const int64_t id = m_db->insertMemory(rec);
    if (id > 0) {
        exportProjectOrGlobal(normScope, normPid);
        if (isProject) {
            const auto pOpt = m_db->getProject(*normPid);
            const QString pName = pOpt ? pOpt->name : QString::number(*normPid);
            m_lastSavedNotice = QStringLiteral("Checkpoint salvo na Memória do Projeto %1: \"%2\"").arg(pName, title);
        } else {
            m_lastSavedNotice = QStringLiteral("Checkpoint salvo na Memória Global: \"%1\"").arg(title);
        }
        emit lastSavedNoticeChanged();
        refresh(m_lastScopeFilter, m_lastProjectId, m_lastSearchQuery);
    }
    return id;
}

bool MemoryManager::editMemory(qint64 id, const QString& title, const QString& content, bool pinned)
{
    const auto all = m_db->listMemories();
    for (auto m : all) {
        if (m.id == id) {
            m.title = title.trimmed();
            m.content = content.trimmed();
            m.pinned = pinned;
            if (m_db->updateMemory(m)) {
                exportProjectOrGlobal(m.scope, m.projectId);
                refresh(m_lastScopeFilter, m_lastProjectId, m_lastSearchQuery);
                return true;
            }
            return false;
        }
    }
    return false;
}

bool MemoryManager::togglePin(qint64 id)
{
    const auto all = m_db->listMemories();
    for (auto m : all) {
        if (m.id == id) {
            m.pinned = !m.pinned;
            if (m_db->updateMemory(m)) {
                exportProjectOrGlobal(m.scope, m.projectId);
                refresh(m_lastScopeFilter, m_lastProjectId, m_lastSearchQuery);
                return true;
            }
            return false;
        }
    }
    return false;
}

bool MemoryManager::removeMemory(qint64 id)
{
    const auto all = m_db->listMemories();
    for (const auto& m : all) {
        if (m.id == id) {
            if (m_db->deleteMemory(id)) {
                exportProjectOrGlobal(m.scope, m.projectId);
                refresh(m_lastScopeFilter, m_lastProjectId, m_lastSearchQuery);
                return true;
            }
            return false;
        }
    }
    return false;
}

void MemoryManager::exportProjectOrGlobal(const QString& scope, std::optional<int64_t> projectId)
{
    if (!m_settings) return;
    if (scope == QStringLiteral("project") && projectId.has_value() && *projectId > 0) {
        const auto pOpt = m_db->getProject(*projectId);
        const QString heading = pOpt
            ? QStringLiteral("Memórias do Projeto: %1").arg(pOpt->name)
            : QStringLiteral("Memórias do Projeto %1").arg(*projectId);
        const auto mems = m_db->listMemories(QStringLiteral("project"), projectId);
        MarkdownExporter::exportScopeToMarkdown(
            m_settings->memoriesExportDir(),
            QStringLiteral("project_%1.md").arg(*projectId),
            heading,
            mems);
    } else {
        const auto mems = m_db->listMemories(QStringLiteral("global"), std::nullopt);
        MarkdownExporter::exportScopeToMarkdown(
            m_settings->memoriesExportDir(),
            QStringLiteral("global.md"),
            QStringLiteral("Memória Global — DFDX047"),
            mems);
    }
}

void MemoryManager::syncMarkdownExports()
{
    exportProjectOrGlobal(QStringLiteral("global"), std::nullopt);
    const auto projs = m_db->listProjects();
    for (const auto& p : projs) {
        exportProjectOrGlobal(QStringLiteral("project"), p.id);
    }
}

void MemoryManager::clearNotice()
{
    if (!m_lastSavedNotice.isEmpty()) {
        m_lastSavedNotice.clear();
        emit lastSavedNoticeChanged();
    }
}

} // namespace dfdx
