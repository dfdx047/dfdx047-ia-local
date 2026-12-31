// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "core/ArtifactPreviewServer.h"
#include "core/Database.h"
#include "core/FileExporter.h"
#include "platform/PlatformBridge.h"

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace dfdx {

class ArtifactManager;

class ArtifactSvgProvider : public QQuickImageProvider {
public:
    explicit ArtifactSvgProvider(ArtifactManager* manager);
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    ArtifactManager* m_manager = nullptr;
};

class ArtifactManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList artifacts READ artifacts NOTIFY artifactsChanged)
    Q_PROPERTY(int artifactCount READ artifactCount NOTIFY artifactsChanged)
    Q_PROPERTY(QString selectedArtifactId READ selectedArtifactId NOTIFY currentArtifactChanged)
    Q_PROPERTY(QVariantMap currentArtifact READ currentArtifact NOTIFY currentArtifactChanged)
    Q_PROPERTY(int viewingVersion READ viewingVersion NOTIFY currentArtifactChanged)
    Q_PROPERTY(QVariantList currentDiffLines READ currentDiffLines NOTIFY currentArtifactChanged)
    Q_PROPERTY(int diffAdded READ diffAdded NOTIFY currentArtifactChanged)
    Q_PROPERTY(int diffRemoved READ diffRemoved NOTIFY currentArtifactChanged)
    Q_PROPERTY(int svgRevision READ svgRevision NOTIFY currentArtifactChanged)
    Q_PROPERTY(bool previewServerRunning READ previewServerRunning NOTIFY previewStateChanged)
    Q_PROPERTY(QString livePreviewUrl READ livePreviewUrl NOTIFY previewStateChanged)
    Q_PROPERTY(QString lastExportMessage READ lastExportMessage NOTIFY exportNoticeChanged)
    Q_PROPERTY(QString activeWorkingDir READ activeWorkingDir NOTIFY projectMarkdownFilesChanged)
    Q_PROPERTY(QVariantList projectMarkdownFiles READ projectMarkdownFiles NOTIFY projectMarkdownFilesChanged)
    Q_PROPERTY(bool hasProjectReadme READ hasProjectReadme NOTIFY projectMarkdownFilesChanged)
    Q_PROPERTY(QString projectReadmePath READ projectReadmePath NOTIFY projectMarkdownFilesChanged)

public:
    explicit ArtifactManager(AppSettings* settings,
                             Database* db,
                             PlatformBridge* platform = nullptr,
                             QObject* parent = nullptr);
    ~ArtifactManager() override;

    QVariantList artifacts() const { return m_artifacts; }
    int artifactCount() const { return m_artifacts.size(); }
    QString selectedArtifactId() const { return m_selectedArtifactId; }
    QVariantMap currentArtifact() const { return m_currentArtifact; }
    int viewingVersion() const { return m_viewingVersion; }
    QVariantList currentDiffLines() const { return m_currentDiffLines; }
    int diffAdded() const { return m_diffAdded; }
    int diffRemoved() const { return m_diffRemoved; }
    int svgRevision() const { return m_svgRevision; }
    bool previewServerRunning() const { return m_previewServer.isRunning(); }
    QString livePreviewUrl() const;
    QString lastExportMessage() const { return m_lastExportMessage; }
    QString activeWorkingDir() const { return m_activeWorkingDir; }
    QVariantList projectMarkdownFiles() const { return m_projectMarkdownFiles; }
    bool hasProjectReadme() const { return !m_projectReadmePath.isEmpty(); }
    QString projectReadmePath() const { return m_projectReadmePath; }

    void setActiveChat(qint64 chatId,
                       std::optional<int64_t> projectId = std::nullopt,
                       const QString& workingDir = QString());
    void setRuntimeWorkingDir(const QString& workingDir);
    QString resolveTargetDir(qint64 chatId) const;
    QString canonicalSessionSummaryPath(qint64 chatId) const;

    struct OpResult {
        bool ok = false;
        QString artifactId;
        QString title;
        QString kind;
        QString language;
        QString filePath;
        bool isSessionSummary = false;
        int version = 1;
        QString message;
    };

    OpResult createArtifact(qint64 chatId,
                            std::optional<int64_t> projectId,
                            const QString& title,
                            const QString& kind,
                            const QString& language,
                            const QString& content,
                            const QString& summary = QString(),
                            const QString& explicitId = QString(),
                            const QString& filePath = QString(),
                            bool isSessionSummary = false,
                            bool writeToDisk = true);

    OpResult updateArtifact(const QString& artifactId,
                            const QString& content,
                            const QString& summary = QString(),
                            const QString& newTitle = QString(),
                            const QString& newKind = QString(),
                            const QString& newLanguage = QString(),
                            bool writeToDisk = true);

    OpResult patchArtifact(const QString& artifactId,
                           const QString& search,
                           const QString& replace,
                           const QString& summary = QString());

    OpResult upsertSessionSummaryMarkdown(qint64 chatId,
                                          std::optional<int64_t> projectId,
                                          const QString& title,
                                          const QString& content,
                                          const QString& summary = QString());

    OpResult syncMarkdownFileFromDisk(qint64 chatId,
                                      std::optional<int64_t> projectId,
                                      const QString& absFilePath,
                                      const QString& content,
                                      const QString& summary = QString(),
                                      bool emitActivity = true);

    QString contentForSvgProvider(const QString& artifactId, int version) const;
    QString consumeManualEditNotices(qint64 chatId);

    FileExporter* exporter() { return &m_exporter; }
    ArtifactPreviewServer* previewServer() { return &m_previewServer; }

    Q_INVOKABLE void reloadForActiveChat();
    Q_INVOKABLE void selectArtifact(const QString& artifactId, int version = 0);
    Q_INVOKABLE void selectVersion(int version);
    Q_INVOKABLE QString promoteCodeBlock(const QString& language, const QString& content, const QString& suggestedTitle = QString());
    Q_INVOKABLE bool saveManualEdit(const QString& artifactId, const QString& newContent, const QString& summary = QString());
    Q_INVOKABLE bool renameArtifact(const QString& artifactId, const QString& newTitle);
    Q_INVOKABLE bool deleteArtifact(const QString& artifactId);
    Q_INVOKABLE QVariantMap getArtifactCardInfo(const QString& artifactId) const;
    Q_INVOKABLE QString startLivePreview(const QString& artifactId);
    Q_INVOKABLE void openLivePreview(const QString& artifactId);
    Q_INVOKABLE void stopLivePreview();
    Q_INVOKABLE QVariantMap exportCurrentArtifact(const QString& format, const QString& customFilename = QString());
    Q_INVOKABLE void openExportedPath(const QString& path) const;
    Q_INVOKABLE void openExportedFolder(const QString& path) const;
    Q_INVOKABLE void clearExportNotice();
    Q_INVOKABLE void refreshProjectMarkdownFiles();
    Q_INVOKABLE bool openMarkdownFile(const QString& pathOrRelative, const QString& baseDirOverride = QString());
    Q_INVOKABLE bool openProjectReadme();
    Q_INVOKABLE bool reloadArtifactFromDisk(const QString& artifactId);
    Q_INVOKABLE QVariantMap saveArtifactCopyAs(const QString& artifactId, const QString& destPathOrUrl);

    static QString normalizeKind(const QString& kind, const QString& language);
    static bool isMarkdownFileName(const QString& path);
    static bool isReadmeFileName(const QString& path);

signals:
    void artifactsChanged();
    void currentArtifactChanged();
    void artifactActivityOccurred(const QString& artifactId);
    void previewStateChanged();
    void exportNoticeChanged();
    void projectMarkdownFilesChanged();

private:
    void refreshCurrentArtifactState();
    void syncPreviewServerIfActive(const QString& artifactId);
    QString compactDisplayPath(const QString& absPath) const;
    static bool writeTextFileAtomic(const QString& absPath, const QString& content, QString* errOut = nullptr);

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    PlatformBridge* m_platform = nullptr;
    FileExporter m_exporter;
    ArtifactPreviewServer m_previewServer;

    qint64 m_activeChatId = 0;
    std::optional<int64_t> m_activeProjectId;
    QString m_projectWorkingDir;
    QString m_runtimeWorkingDir;
    QString m_activeWorkingDir;
    QVariantList m_projectMarkdownFiles;
    QString m_projectReadmePath;

    QVariantList m_artifacts;
    QString m_selectedArtifactId;
    QVariantMap m_currentArtifact;
    int m_viewingVersion = 1;
    QVariantList m_currentDiffLines;
    int m_diffAdded = 0;
    int m_diffRemoved = 0;
    int m_svgRevision = 0;
    QString m_lastExportMessage;

    mutable QMutex m_svgMutex;
    mutable QHash<QString, QString> m_svgCache; // "id|ver" -> svg content
    QHash<qint64, QStringList> m_pendingManualEdits;
};

} // namespace dfdx
