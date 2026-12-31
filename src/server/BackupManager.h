// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "core/Database.h"
#include "core/MemoryManager.h"

#include <QObject>
#include <QVariantList>

namespace dfdx {

class BackupManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList backups READ backups NOTIFY backupsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString roadmapText READ roadmapText NOTIFY roadmapChanged)

public:
    explicit BackupManager(AppSettings* settings,
                           Database* db,
                           MemoryManager* memory,
                           QObject* parent = nullptr);

    QVariantList backups() const { return m_backups; }
    bool busy() const { return m_busy; }
    QString statusMessage() const { return m_statusMessage; }
    QString roadmapText() const { return m_roadmapText; }

    Q_INVOKABLE void refreshBackups();
    Q_INVOKABLE void backupNow();
    Q_INVOKABLE void restoreBackup(const QString& archivePath);

    Q_INVOKABLE void loadRoadmap();
    Q_INVOKABLE void saveRoadmap(const QString& fullMarkdown);
    Q_INVOKABLE void appendIdea(const QString& title, const QString& details);

signals:
    void backupsChanged();
    void busyChanged();
    void statusChanged();
    void roadmapChanged();
    void dataRestored();

private:
    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    MemoryManager* m_memory = nullptr;

    QVariantList m_backups;
    bool m_busy = false;
    QString m_statusMessage;
    QString m_roadmapText;
};

} // namespace dfdx
