// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/Database.h"
#include "platform/PlatformBridge.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace dfdx {

class ActivityTracker : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool isRunning READ isRunning NOTIFY activityChanged)
    Q_PROPERTY(QString liveStatusText READ liveStatusText NOTIFY activityChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY activityChanged)
    Q_PROPERTY(int totalAdded READ totalAdded NOTIFY activityChanged)
    Q_PROPERTY(int totalRemoved READ totalRemoved NOTIFY activityChanged)
    Q_PROPERTY(int touchedFileCount READ touchedFileCount NOTIFY activityChanged)
    Q_PROPERTY(int modifiedFileCount READ modifiedFileCount NOTIFY activityChanged)
    Q_PROPERTY(int timelineCount READ timelineCount NOTIFY activityChanged)
    Q_PROPERTY(QVariantList files READ files NOTIFY activityChanged)
    Q_PROPERTY(QVariantList timeline READ timeline NOTIFY activityChanged)
    Q_PROPERTY(QString selectedFilePath READ selectedFilePath NOTIFY selectedFileChanged)
    Q_PROPERTY(QVariantMap selectedFile READ selectedFile NOTIFY selectedFileChanged)
    Q_PROPERTY(QVariantMap pendingApproval READ pendingApproval NOTIFY activityChanged)
    Q_PROPERTY(bool hasPendingApproval READ hasPendingApproval NOTIFY activityChanged)

public:
    explicit ActivityTracker(Database* db, PlatformBridge* platform = nullptr, QObject* parent = nullptr);

    bool isRunning() const { return m_isRunning; }
    QString liveStatusText() const { return m_liveStatusText; }
    QString summaryText() const { return m_summaryText; }
    int totalAdded() const { return m_totalAdded; }
    int totalRemoved() const { return m_totalRemoved; }
    int touchedFileCount() const { return m_files.size(); }
    int modifiedFileCount() const { return m_modifiedFileCount; }
    int timelineCount() const { return m_timeline.size(); }
    QVariantList files() const { return m_files; }
    QVariantList timeline() const { return m_timeline; }
    QString selectedFilePath() const { return m_selectedFilePath; }
    QVariantMap selectedFile() const;
    QVariantMap pendingApproval() const { return m_pendingApproval; }
    bool hasPendingApproval() const { return !m_pendingApproval.isEmpty(); }

    void setActiveChat(qint64 chatId, const QString& workingDir = QString());

    void onToolStarted(const QString& toolCallId,
                       const QString& toolName,
                       const QString& argumentsJson,
                       const QString& workingDir,
                       const QString& resolvedPath = QString(),
                       const QString& beforeContent = QString());

    void onToolAwaitingApproval(const QString& toolCallId,
                                const QString& toolName,
                                const QString& argumentsJson,
                                const QString& workingDir,
                                const QString& resolvedPath,
                                const QString& beforeContent,
                                const QString& proposedAfterContent);

    void onToolFinished(const QString& toolCallId,
                        const QString& toolName,
                        const QString& argumentsJson,
                        const QString& status,
                        const QString& summary,
                        const QString& output,
                        qint64 durationMs,
                        const QString& workingDir,
                        const QString& resolvedPath = QString(),
                        bool existedBefore = true,
                        const QString& beforeContent = QString(),
                        const QString& afterContent = QString());

    void setAgentIdle();

    Q_INVOKABLE void selectFile(const QString& path);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE QString readCurrentFileContent(const QString& path) const;
    Q_INVOKABLE void openFileExternal(const QString& path) const;
    Q_INVOKABLE void openFolderExternal(const QString& path) const;
    Q_INVOKABLE void clearCurrentChat();

signals:
    void activityChanged();
    void selectedFileChanged();
    void liveCodeActivityOccurred();

private:
    struct FileEntry {
        QString path;
        QString displayPath;
        QString status; // "read" | "modified" | "created"
        int added = 0;
        int removed = 0;
        QVariantList diffLines;
        QString unifiedDiff;
        bool hasBaseline = false;
        QString baselineContent;
        bool existedOriginally = true;
    };

    QString compactDisplayPath(const QString& absPath, const QString& workingDir) const;
    QString formatLiveVerb(const QString& toolName, const QString& target) const;
    void rebuildExposedLists();
    void persistToDb();
    void loadFromDb(qint64 chatId);

    Database* m_db = nullptr;
    PlatformBridge* m_platform = nullptr;

    qint64 m_chatId = 0;
    QString m_workingDir;

    bool m_isRunning = false;
    QString m_liveStatusText;
    QString m_summaryText;
    int m_totalAdded = 0;
    int m_totalRemoved = 0;
    int m_modifiedFileCount = 0;

    QVector<FileEntry> m_fileEntries;
    QHash<QString, int> m_fileIndex; // absPath -> index in m_fileEntries

    QVariantList m_files;
    QVariantList m_timeline;
    QString m_selectedFilePath;
    QVariantMap m_pendingApproval;
};

} // namespace dfdx
