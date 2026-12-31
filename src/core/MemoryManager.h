// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "core/Database.h"

#include <QObject>
#include <QVariantList>
#include <optional>

namespace dfdx {

class MemoryManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList memories READ memories NOTIFY memoriesChanged)
    Q_PROPERTY(QString lastSavedNotice READ lastSavedNotice NOTIFY lastSavedNoticeChanged)

public:
    explicit MemoryManager(AppSettings* settings, Database* db, QObject* parent = nullptr);

    QVariantList memories() const { return m_memories; }
    QString lastSavedNotice() const { return m_lastSavedNotice; }

    QVector<MemoryRecord> effectiveMemories(MemoryMode mode, std::optional<int64_t> projectId) const;
    QString formatPromptBlock(MemoryMode mode, std::optional<int64_t> projectId) const;

    Q_INVOKABLE void refresh(const QString& scopeFilter = QString(),
                           qint64 projectId = 0,
                           const QString& searchQuery = QString());
    Q_INVOKABLE qint64 addMemory(const QString& scope,
                                 qint64 projectId,
                                 const QString& title,
                                 const QString& content,
                                 bool pinned = false,
                                 const QString& source = QStringLiteral("user"));
    qint64 upsertChatCheckpoint(const QString& scope,
                                std::optional<int64_t> projectId,
                                int64_t chatId,
                                const QString& chatTitle,
                                const QString& summaryContent);
    Q_INVOKABLE bool editMemory(qint64 id, const QString& title, const QString& content, bool pinned);
    Q_INVOKABLE bool togglePin(qint64 id);
    Q_INVOKABLE bool removeMemory(qint64 id);
    Q_INVOKABLE void syncMarkdownExports();
    Q_INVOKABLE void clearNotice();

signals:
    void memoriesChanged();
    void lastSavedNoticeChanged();

private:
    void exportProjectOrGlobal(const QString& scope, std::optional<int64_t> projectId);

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    QVariantList m_memories;
    QString m_lastScopeFilter;
    qint64 m_lastProjectId = 0;
    QString m_lastSearchQuery;
    QString m_lastSavedNotice;
};

} // namespace dfdx
