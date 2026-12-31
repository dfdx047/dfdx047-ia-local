// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/ArtifactManager.h"
#include "core/DiffUtil.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QQueue>
#include <QSaveFile>
#include <QSet>
#include <QSvgRenderer>
#include <QUrl>
#include <QUuid>
#include <algorithm>

namespace dfdx {

ArtifactSvgProvider::ArtifactSvgProvider(ArtifactManager* manager)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_manager(manager)
{
}

QImage ArtifactSvgProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    // Format: "<artifactId>/<version>/<rev>"
    const QStringList parts = id.split(QLatin1Char('/'));
    const QString artId = parts.size() >= 1 ? QUrl::fromPercentEncoding(parts[0].toUtf8()) : QString();
    const int ver = parts.size() >= 2 ? parts[1].toInt() : 0;

    const QString svgContent = m_manager ? m_manager->contentForSvgProvider(artId, ver) : QString();
    QSvgRenderer renderer(svgContent.toUtf8());
    if (!renderer.isValid()) {
        QImage empty(320, 200, QImage::Format_ARGB32_Premultiplied);
        empty.fill(Qt::transparent);
        if (size) *size = empty.size();
        return empty;
    }

    QSize base = renderer.defaultSize();
    if (!base.isValid() || base.width() <= 0 || base.height() <= 0) {
        const QRectF vb = renderer.viewBoxF();
        base = (vb.isValid() && vb.width() > 0 && vb.height() > 0)
            ? QSize(qRound(vb.width()), qRound(vb.height()))
            : QSize(640, 480);
    }

    const int targetW = (requestedSize.width() > 0) ? qBound(32, requestedSize.width(), 2400) : qBound(64, base.width() * 2, 1600);
    const int targetH = (requestedSize.height() > 0)
        ? qBound(32, requestedSize.height(), 2400)
        : qBound(64, qRound(static_cast<double>(targetW) * base.height() / qMax(1, base.width())), 1600);

    QImage img(targetW, targetH, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        renderer.render(&painter, QRectF(0, 0, targetW, targetH));
    }
    if (size) *size = img.size();
    return img;
}

ArtifactManager::ArtifactManager(AppSettings* settings,
                                 Database* db,
                                 PlatformBridge* platform,
                                 QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
    , m_platform(platform)
    , m_exporter(settings)
{
    connect(&m_previewServer, &ArtifactPreviewServer::runningChanged,
            this, &ArtifactManager::previewStateChanged);
}

ArtifactManager::~ArtifactManager()
{
    m_previewServer.stop();
}

QString ArtifactManager::normalizeKind(const QString& kind, const QString& language)
{
    const QString k = kind.trimmed().toLower();
    if (k == QStringLiteral("html") || k == QStringLiteral("react") || k == QStringLiteral("qml")
        || k == QStringLiteral("svg") || k == QStringLiteral("markdown")
        || k == QStringLiteral("code") || k == QStringLiteral("csv")) {
        return k;
    }
    const QString l = language.trimmed().toLower();
    if (l == QStringLiteral("html") || l == QStringLiteral("htm")) return QStringLiteral("html");
    if (l == QStringLiteral("jsx") || l == QStringLiteral("tsx") || l == QStringLiteral("react")) return QStringLiteral("react");
    if (l == QStringLiteral("qml")) return QStringLiteral("qml");
    if (l == QStringLiteral("svg")) return QStringLiteral("svg");
    if (l == QStringLiteral("md") || l == QStringLiteral("markdown")) return QStringLiteral("markdown");
    if (l == QStringLiteral("csv") || l == QStringLiteral("tsv")) return QStringLiteral("csv");
    return QStringLiteral("code");
}

bool ArtifactManager::isMarkdownFileName(const QString& path)
{
    const QString ext = QFileInfo(path.trimmed()).suffix().toLower();
    return ext == QStringLiteral("md") || ext == QStringLiteral("markdown") || ext == QStringLiteral("mdx");
}

bool ArtifactManager::isReadmeFileName(const QString& path)
{
    const QString name = QFileInfo(path.trimmed()).fileName().toLower();
    return name == QStringLiteral("readme.md")
        || name == QStringLiteral("readme.markdown")
        || name.startsWith(QStringLiteral("readme."))
        || name.startsWith(QStringLiteral("readme_"))
        || name.startsWith(QStringLiteral("readme-"));
}

bool ArtifactManager::writeTextFileAtomic(const QString& absPath, const QString& content, QString* errOut)
{
    if (absPath.trimmed().isEmpty()) {
        if (errOut) *errOut = QStringLiteral("Caminho de arquivo vazio.");
        return false;
    }
    const QFileInfo fi(absPath);
    QDir().mkpath(fi.absolutePath());
    QSaveFile f(absPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errOut) *errOut = f.errorString();
        return false;
    }
    f.write(content.toUtf8());
    if (!f.commit()) {
        if (errOut) *errOut = f.errorString();
        return false;
    }
    return true;
}

QString ArtifactManager::livePreviewUrl() const
{
    if (!m_previewServer.isRunning() || m_selectedArtifactId.isEmpty()) return {};
    return m_previewServer.previewUrlFor(m_selectedArtifactId);
}

void ArtifactManager::setActiveChat(qint64 chatId, std::optional<int64_t> projectId, const QString& workingDir)
{
    m_activeChatId = chatId;
    m_activeProjectId = projectId;
    m_projectWorkingDir = workingDir.trimmed();
    m_runtimeWorkingDir.clear();
    m_activeWorkingDir = m_projectWorkingDir;
    m_selectedArtifactId.clear();
    m_viewingVersion = 1;
    reloadForActiveChat();
    refreshProjectMarkdownFiles();
}

void ArtifactManager::setRuntimeWorkingDir(const QString& workingDir)
{
    const QString clean = workingDir.trimmed();
    if (clean.isEmpty() || !QDir(clean).exists()) return;
    if (!m_projectWorkingDir.isEmpty() && QDir(m_projectWorkingDir).exists()) {
        // Project workingDir takes precedence as the workspace root
        return;
    }
    const QString abs = QDir::cleanPath(QFileInfo(clean).absoluteFilePath());
    if (m_runtimeWorkingDir == abs) return;
    m_runtimeWorkingDir = abs;
    m_activeWorkingDir = abs;
    refreshProjectMarkdownFiles();
}

QString ArtifactManager::resolveTargetDir(qint64 chatId) const
{
    if (!m_projectWorkingDir.isEmpty() && QDir(m_projectWorkingDir).exists()) {
        return QDir::cleanPath(QFileInfo(m_projectWorkingDir).absoluteFilePath());
    }
    if (!m_runtimeWorkingDir.isEmpty() && QDir(m_runtimeWorkingDir).exists()) {
        return QDir::cleanPath(QFileInfo(m_runtimeWorkingDir).absoluteFilePath());
    }
    if (m_db && chatId > 0) {
        const auto chatOpt = m_db->getChat(chatId);
        if (chatOpt.has_value() && chatOpt->projectId.has_value()) {
            const auto projOpt = m_db->getProject(*chatOpt->projectId);
            if (projOpt.has_value() && !projOpt->workingDir.trimmed().isEmpty() && QDir(projOpt->workingDir.trimmed()).exists()) {
                return QDir::cleanPath(QFileInfo(projOpt->workingDir.trimmed()).absoluteFilePath());
            }
        }
    }
    const QString fallbackBase = m_settings ? m_settings->exportsDir() : (QDir::homePath() + QStringLiteral("/DFDX047_exports"));
    return QDir::cleanPath(fallbackBase + QStringLiteral("/chat_%1").arg(qMax<qint64>(1, chatId)));
}

QString ArtifactManager::canonicalSessionSummaryPath(qint64 chatId) const
{
    return QDir::cleanPath(resolveTargetDir(chatId) + QStringLiteral("/RESUMO_SESSAO.md"));
}

QString ArtifactManager::compactDisplayPath(const QString& absPath) const
{
    if (absPath.trimmed().isEmpty()) return {};
    const QString cleanAbs = QDir::cleanPath(QFileInfo(absPath).absoluteFilePath());
    if (!m_activeWorkingDir.isEmpty()) {
        const QString cleanBase = QDir::cleanPath(QFileInfo(m_activeWorkingDir).absoluteFilePath());
        if (cleanAbs.startsWith(cleanBase + QLatin1Char('/'))) {
            return cleanAbs.mid(cleanBase.size() + 1);
        }
    }
    return QFileInfo(cleanAbs).fileName();
}

void ArtifactManager::reloadForActiveChat()
{
    m_artifacts.clear();
    if (m_db && m_activeChatId > 0) {
        const auto list = m_db->listArtifactsForChat(m_activeChatId);
        for (const auto& a : list) {
            m_artifacts.append(QVariantMap{
                {QStringLiteral("id"), a.id},
                {QStringLiteral("chatId"), static_cast<qint64>(a.chatId)},
                {QStringLiteral("title"), a.title},
                {QStringLiteral("kind"), a.kind},
                {QStringLiteral("language"), a.language},
                {QStringLiteral("filePath"), a.filePath},
                {QStringLiteral("displayPath"), compactDisplayPath(a.filePath)},
                {QStringLiteral("isSessionSummary"), a.isSessionSummary},
                {QStringLiteral("isReadme"), isReadmeFileName(a.filePath)},
                {QStringLiteral("currentVersion"), a.currentVersion},
                {QStringLiteral("updatedAt"), a.updatedAt}
            });
        }
    }

    if (m_selectedArtifactId.isEmpty() && !m_artifacts.isEmpty()) {
        m_selectedArtifactId = m_artifacts.first().toMap().value(QStringLiteral("id")).toString();
        m_viewingVersion = 0;
    } else if (!m_selectedArtifactId.isEmpty()) {
        bool exists = false;
        for (const auto& item : m_artifacts) {
            if (item.toMap().value(QStringLiteral("id")).toString() == m_selectedArtifactId) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            m_selectedArtifactId = m_artifacts.isEmpty()
                ? QString()
                : m_artifacts.first().toMap().value(QStringLiteral("id")).toString();
            m_viewingVersion = 0;
        }
    }

    emit artifactsChanged();
    refreshCurrentArtifactState();
}

ArtifactManager::OpResult ArtifactManager::createArtifact(qint64 chatId,
                                                          std::optional<int64_t> projectId,
                                                          const QString& title,
                                                          const QString& kind,
                                                          const QString& language,
                                                          const QString& content,
                                                          const QString& summary,
                                                          const QString& explicitId,
                                                          const QString& filePath,
                                                          bool isSessionSummary,
                                                          bool writeToDisk)
{
    OpResult res;
    if (!m_db || chatId <= 0) {
        res.message = QStringLiteral("Chat inválido para criar artefato.");
        return res;
    }

    const QString normKind = normalizeKind(kind, language);
    if (normKind == QStringLiteral("markdown") && isSessionSummary) {
        return upsertSessionSummaryMarkdown(chatId, projectId, title, content, summary);
    }

    QString resolvedFilePath;
    if (!filePath.trimmed().isEmpty()) {
        const QString rawPath = filePath.trimmed();
        if (QFileInfo(rawPath).isAbsolute()) {
            resolvedFilePath = QDir::cleanPath(rawPath);
        } else {
            resolvedFilePath = QDir::cleanPath(resolveTargetDir(chatId) + QLatin1Char('/') + rawPath);
        }
        if (normKind == QStringLiteral("markdown") && QFileInfo(resolvedFilePath).suffix().isEmpty()) {
            resolvedFilePath += QStringLiteral(".md");
        }
        // Prevent duplicate artifacts for the exact same file path in this chat
        if (const auto byPath = m_db->findArtifactByFilePath(chatId, resolvedFilePath)) {
            return updateArtifact(byPath->id, content, summary, title, normKind, language, writeToDisk);
        }
    }

    QString artId = explicitId.trimmed();
    if (artId.isEmpty()) {
        artId = QStringLiteral("art_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12));
    } else if (m_db->getArtifact(artId).has_value()) {
        // If explicit ID already exists in same chat, treat as update cleanly
        const auto existing = m_db->getArtifact(artId);
        if (existing->chatId == chatId) {
            return updateArtifact(artId, content, summary, title, normKind, language, writeToDisk);
        }
        artId = QStringLiteral("art_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12));
    }

    if (writeToDisk && !resolvedFilePath.isEmpty()) {
        QString writeErr;
        if (!writeTextFileAtomic(resolvedFilePath, content, &writeErr)) {
            res.message = QStringLiteral("Falha ao gravar arquivo %1: %2").arg(resolvedFilePath, writeErr);
            return res;
        }
    }

    ArtifactRecord rec;
    rec.id = artId;
    rec.chatId = chatId;
    rec.projectId = projectId;
    if (!title.trimmed().isEmpty()) {
        rec.title = title.trimmed();
    } else if (!resolvedFilePath.isEmpty()) {
        rec.title = QFileInfo(resolvedFilePath).fileName();
    } else {
        rec.title = QStringLiteral("Artefato %1").arg(normKind.toUpper());
    }
    rec.kind = normKind;
    rec.language = language.trimmed().isEmpty() ? normKind : language.trimmed();
    rec.filePath = resolvedFilePath;
    rec.isSessionSummary = isSessionSummary || (QFileInfo(resolvedFilePath).fileName().compare(QStringLiteral("RESUMO_SESSAO.md"), Qt::CaseInsensitive) == 0);
    rec.currentVersion = 1;

    if (!m_db->createArtifact(rec, content, summary.isEmpty() ? QStringLiteral("Versão inicial") : summary)) {
        res.message = QStringLiteral("Falha ao persistir artefato: %1").arg(m_db->lastError());
        return res;
    }

    res.ok = true;
    res.artifactId = rec.id;
    res.title = rec.title;
    res.kind = rec.kind;
    res.language = rec.language;
    res.filePath = rec.filePath;
    res.isSessionSummary = rec.isSessionSummary;
    res.version = 1;
    res.message = rec.filePath.isEmpty()
        ? QStringLiteral("Artefato \"%1\" criado (v1, id=%2)").arg(rec.title, rec.id)
        : QStringLiteral("Artefato \"%1\" salvo em %2 (v1, id=%3)").arg(rec.title, rec.filePath, rec.id);

    if (chatId == m_activeChatId) {
        m_selectedArtifactId = rec.id;
        m_viewingVersion = 1;
        reloadForActiveChat();
        if (!rec.filePath.isEmpty()) {
            refreshProjectMarkdownFiles();
        }
        syncPreviewServerIfActive(rec.id);
        emit artifactActivityOccurred(rec.id);
    }
    return res;
}

ArtifactManager::OpResult ArtifactManager::updateArtifact(const QString& artifactId,
                                                          const QString& content,
                                                          const QString& summary,
                                                          const QString& newTitle,
                                                          const QString& newKind,
                                                          const QString& newLanguage,
                                                          bool writeToDisk)
{
    OpResult res;
    if (!m_db || artifactId.trimmed().isEmpty()) {
        res.message = QStringLiteral("artifact_id inválido.");
        return res;
    }
    const auto recOpt = m_db->getArtifact(artifactId.trimmed());
    if (!recOpt.has_value()) {
        res.message = QStringLiteral("Artefato não encontrado: %1").arg(artifactId);
        return res;
    }

    if (writeToDisk && !recOpt->filePath.trimmed().isEmpty()) {
        QString writeErr;
        if (!writeTextFileAtomic(recOpt->filePath, content, &writeErr)) {
            res.message = QStringLiteral("Falha ao atualizar arquivo %1: %2").arg(recOpt->filePath, writeErr);
            return res;
        }
    }

    const int nextVer = recOpt->currentVersion + 1;
    const QString normKind = newKind.trimmed().isEmpty() ? QString() : normalizeKind(newKind, newLanguage);
    const QString sum = summary.trimmed().isEmpty() ? QStringLiteral("Atualização v%1").arg(nextVer) : summary.trimmed();

    if (!m_db->addArtifactVersion(recOpt->id, nextVer, content, sum, newTitle.trimmed(), normKind, newLanguage.trimmed())) {
        res.message = QStringLiteral("Falha ao salvar versão v%1: %2").arg(nextVer).arg(m_db->lastError());
        return res;
    }

    res.ok = true;
    res.artifactId = recOpt->id;
    res.title = newTitle.trimmed().isEmpty() ? recOpt->title : newTitle.trimmed();
    res.kind = normKind.isEmpty() ? recOpt->kind : normKind;
    res.language = newLanguage.trimmed().isEmpty() ? recOpt->language : newLanguage.trimmed();
    res.filePath = recOpt->filePath;
    res.isSessionSummary = recOpt->isSessionSummary;
    res.version = nextVer;
    res.message = recOpt->filePath.isEmpty()
        ? QStringLiteral("Artefato \"%1\" atualizado para v%2").arg(res.title).arg(nextVer)
        : QStringLiteral("Artefato \"%1\" atualizado em %2 (v%3)").arg(res.title, recOpt->filePath).arg(nextVer);

    if (recOpt->chatId == m_activeChatId) {
        m_selectedArtifactId = recOpt->id;
        m_viewingVersion = nextVer;
        reloadForActiveChat();
        if (!recOpt->filePath.isEmpty()) {
            refreshProjectMarkdownFiles();
        }
        syncPreviewServerIfActive(recOpt->id);
        emit artifactActivityOccurred(recOpt->id);
    }
    return res;
}

ArtifactManager::OpResult ArtifactManager::upsertSessionSummaryMarkdown(qint64 chatId,
                                                                        std::optional<int64_t> projectId,
                                                                        const QString& title,
                                                                        const QString& content,
                                                                        const QString& summary)
{
    OpResult res;
    if (!m_db || chatId <= 0) {
        res.message = QStringLiteral("Chat inválido para resumo Markdown.");
        return res;
    }

    const QString targetPath = canonicalSessionSummaryPath(chatId);
    const QString effTitle = title.trimmed().isEmpty() ? QStringLiteral("Resumo da Sessão") : title.trimmed();
    const QString effSummary = summary.trimmed().isEmpty() ? QStringLiteral("Resumo atualizado da sessão") : summary.trimmed();

    std::optional<ArtifactRecord> existing = m_db->findSessionSummaryArtifact(chatId);
    if (!existing.has_value()) {
        existing = m_db->findArtifactByFilePath(chatId, targetPath);
    }

    if (existing.has_value()) {
        if (existing->filePath != targetPath || !existing->isSessionSummary) {
            m_db->updateArtifactFileLink(existing->id, targetPath, true);
        }
        return updateArtifact(existing->id, content, effSummary, effTitle, QStringLiteral("markdown"), QStringLiteral("md"), true);
    }

    QString writeErr;
    if (!writeTextFileAtomic(targetPath, content, &writeErr)) {
        res.message = QStringLiteral("Falha ao gravar %1: %2").arg(targetPath, writeErr);
        return res;
    }

    ArtifactRecord rec;
    rec.id = QStringLiteral("art_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12));
    rec.chatId = chatId;
    rec.projectId = projectId;
    rec.title = effTitle;
    rec.kind = QStringLiteral("markdown");
    rec.language = QStringLiteral("md");
    rec.filePath = targetPath;
    rec.isSessionSummary = true;
    rec.currentVersion = 1;

    if (!m_db->createArtifact(rec, content, effSummary)) {
        res.message = QStringLiteral("Falha ao persistir resumo da sessão: %1").arg(m_db->lastError());
        return res;
    }

    res.ok = true;
    res.artifactId = rec.id;
    res.title = rec.title;
    res.kind = rec.kind;
    res.language = rec.language;
    res.filePath = rec.filePath;
    res.isSessionSummary = true;
    res.version = 1;
    res.message = QStringLiteral("Resumo salvo em %1 (v1, id=%2)").arg(rec.filePath, rec.id);

    if (chatId == m_activeChatId) {
        m_selectedArtifactId = rec.id;
        m_viewingVersion = 1;
        reloadForActiveChat();
        refreshProjectMarkdownFiles();
        emit artifactActivityOccurred(rec.id);
    }
    return res;
}

ArtifactManager::OpResult ArtifactManager::syncMarkdownFileFromDisk(qint64 chatId,
                                                                    std::optional<int64_t> projectId,
                                                                    const QString& absFilePath,
                                                                    const QString& content,
                                                                    const QString& summary,
                                                                    bool emitActivity)
{
    OpResult res;
    if (!m_db || chatId <= 0 || absFilePath.trimmed().isEmpty()) {
        res.message = QStringLiteral("Parâmetros inválidos para sincronizar arquivo Markdown.");
        return res;
    }

    const QString cleanPath = QDir::cleanPath(QFileInfo(absFilePath).absoluteFilePath());
    const QString fileName = QFileInfo(cleanPath).fileName();
    const bool isSummary = (fileName.compare(QStringLiteral("RESUMO_SESSAO.md"), Qt::CaseInsensitive) == 0);
    const QString effSummary = summary.trimmed().isEmpty() ? QStringLiteral("Sincronizado do disco") : summary.trimmed();

    if (const auto existing = m_db->findArtifactByFilePath(chatId, cleanPath)) {
        const auto curVer = m_db->getArtifactVersion(existing->id, existing->currentVersion);
        if (curVer.has_value() && curVer->content == content) {
            res.ok = true;
            res.artifactId = existing->id;
            res.title = existing->title;
            res.kind = existing->kind;
            res.language = existing->language;
            res.filePath = existing->filePath;
            res.isSessionSummary = existing->isSessionSummary;
            res.version = existing->currentVersion;
            res.message = QStringLiteral("Arquivo %1 já sincronizado (v%2)").arg(fileName).arg(existing->currentVersion);
            if (chatId == m_activeChatId) {
                m_selectedArtifactId = existing->id;
                m_viewingVersion = existing->currentVersion;
                refreshCurrentArtifactState();
                if (emitActivity) emit artifactActivityOccurred(existing->id);
            }
            return res;
        }
        return updateArtifact(existing->id, content, effSummary, QString(), QStringLiteral("markdown"), QStringLiteral("md"), false);
    }

    ArtifactRecord rec;
    rec.id = QStringLiteral("art_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12));
    rec.chatId = chatId;
    rec.projectId = projectId;
    rec.title = fileName;
    rec.kind = QStringLiteral("markdown");
    rec.language = QStringLiteral("md");
    rec.filePath = cleanPath;
    rec.isSessionSummary = isSummary;
    rec.currentVersion = 1;

    if (!m_db->createArtifact(rec, content, effSummary)) {
        res.message = QStringLiteral("Falha ao registrar arquivo Markdown: %1").arg(m_db->lastError());
        return res;
    }

    res.ok = true;
    res.artifactId = rec.id;
    res.title = rec.title;
    res.kind = rec.kind;
    res.language = rec.language;
    res.filePath = rec.filePath;
    res.isSessionSummary = rec.isSessionSummary;
    res.version = 1;
    res.message = QStringLiteral("Arquivo %1 aberto no visualizador .md (v1)").arg(fileName);

    if (chatId == m_activeChatId) {
        m_selectedArtifactId = rec.id;
        m_viewingVersion = 1;
        reloadForActiveChat();
        refreshProjectMarkdownFiles();
        if (emitActivity) emit artifactActivityOccurred(rec.id);
    }
    return res;
}

ArtifactManager::OpResult ArtifactManager::patchArtifact(const QString& artifactId,
                                                         const QString& search,
                                                         const QString& replace,
                                                         const QString& summary)
{
    OpResult res;
    if (!m_db || artifactId.trimmed().isEmpty()) {
        res.message = QStringLiteral("artifact_id inválido.");
        return res;
    }
    if (search.isEmpty()) {
        res.message = QStringLiteral("Parâmetro 'search' não pode ser vazio em patch.");
        return res;
    }
    const auto recOpt = m_db->getArtifact(artifactId.trimmed());
    if (!recOpt.has_value()) {
        res.message = QStringLiteral("Artefato não encontrado: %1").arg(artifactId);
        return res;
    }
    const auto verOpt = m_db->getArtifactVersion(recOpt->id, recOpt->currentVersion);
    if (!verOpt.has_value()) {
        res.message = QStringLiteral("Versão atual do artefato não encontrada.");
        return res;
    }

    QString updated = verOpt->content;
    const int idx = updated.indexOf(search);
    if (idx < 0) {
        res.message = QStringLiteral("Trecho 'search' não encontrado na versão atual (v%1) de %2.")
                          .arg(recOpt->currentVersion)
                          .arg(recOpt->id);
        return res;
    }
    updated.replace(idx, search.size(), replace);

    return updateArtifact(recOpt->id,
                          updated,
                          summary.trimmed().isEmpty() ? QStringLiteral("Patch incremental") : summary.trimmed());
}

QString ArtifactManager::promoteCodeBlock(const QString& language, const QString& content, const QString& suggestedTitle)
{
    if (m_activeChatId <= 0 || content.trimmed().isEmpty()) return {};
    const QString kind = normalizeKind(QString(), language);
    const QString lang = language.trimmed().isEmpty() ? kind : language.trimmed();
    QString title = suggestedTitle.trimmed();
    if (title.isEmpty()) {
        title = QStringLiteral("Trecho %1").arg(lang.toUpper());
    }
    const auto op = createArtifact(m_activeChatId, m_activeProjectId, title, kind, lang, content,
                                   QStringLiteral("Promovido de bloco de código do chat"));
    return op.ok ? op.artifactId : QString();
}

void ArtifactManager::selectArtifact(const QString& artifactId, int version)
{
    if (artifactId.isEmpty()) return;
    m_selectedArtifactId = artifactId;
    m_viewingVersion = version;
    refreshCurrentArtifactState();
    emit previewStateChanged();
}

void ArtifactManager::selectVersion(int version)
{
    if (m_selectedArtifactId.isEmpty() || version <= 0) return;
    m_viewingVersion = version;
    refreshCurrentArtifactState();
    syncPreviewServerIfActive(m_selectedArtifactId);
}

bool ArtifactManager::saveManualEdit(const QString& artifactId, const QString& newContent, const QString& summary)
{
    const QString sum = summary.trimmed().isEmpty() ? QStringLiteral("Edição manual do usuário") : summary.trimmed();
    const auto op = updateArtifact(artifactId, newContent, sum);
    if (!op.ok) return false;
    if (m_activeChatId > 0) {
        const QString fileNote = op.filePath.isEmpty()
            ? QString()
            : QStringLiteral(" (gravado em %1)").arg(op.filePath);
        m_pendingManualEdits[m_activeChatId].append(
            QStringLiteral("Artefato \"%1\" (id=%2) editado manualmente pelo usuário para v%3%4.")
                .arg(op.title, op.artifactId)
                .arg(op.version)
                .arg(fileNote));
    }
    return true;
}

QString ArtifactManager::consumeManualEditNotices(qint64 chatId)
{
    const auto list = m_pendingManualEdits.take(chatId);
    if (list.isEmpty()) return {};
    return QStringLiteral("\n\n[Atualizações manuais de artefatos pelo usuário]:\n- ") + list.join(QStringLiteral("\n- "));
}

bool ArtifactManager::renameArtifact(const QString& artifactId, const QString& newTitle)
{
    if (!m_db || artifactId.isEmpty() || newTitle.trimmed().isEmpty()) return false;
    if (!m_db->renameArtifact(artifactId, newTitle.trimmed())) return false;
    reloadForActiveChat();
    return true;
}

bool ArtifactManager::deleteArtifact(const QString& artifactId)
{
    if (!m_db || artifactId.isEmpty()) return false;
    if (!m_db->deleteArtifact(artifactId)) return false;
    if (m_selectedArtifactId == artifactId) {
        m_selectedArtifactId.clear();
        m_viewingVersion = 0;
    }
    reloadForActiveChat();
    return true;
}

QVariantMap ArtifactManager::getArtifactCardInfo(const QString& artifactId) const
{
    if (!m_db || artifactId.isEmpty()) return {};
    const auto recOpt = m_db->getArtifact(artifactId);
    if (!recOpt.has_value()) return {};
    return QVariantMap{
        {QStringLiteral("id"), recOpt->id},
        {QStringLiteral("title"), recOpt->title},
        {QStringLiteral("kind"), recOpt->kind},
        {QStringLiteral("language"), recOpt->language},
        {QStringLiteral("version"), recOpt->currentVersion}
    };
}

QString ArtifactManager::contentForSvgProvider(const QString& artifactId, int version) const
{
    const QString key = QStringLiteral("%1|%2").arg(artifactId).arg(version);
    {
        QMutexLocker lock(&m_svgMutex);
        const auto it = m_svgCache.constFind(key);
        if (it != m_svgCache.constEnd()) return it.value();
    }
    if (!m_db || artifactId.isEmpty()) return {};
    int ver = version;
    if (ver <= 0) {
        const auto recOpt = m_db->getArtifact(artifactId);
        if (!recOpt.has_value()) return {};
        ver = recOpt->currentVersion;
    }
    const auto vOpt = m_db->getArtifactVersion(artifactId, ver);
    if (!vOpt.has_value()) return {};
    {
        QMutexLocker lock(&m_svgMutex);
        if (m_svgCache.size() > 64) m_svgCache.clear();
        m_svgCache.insert(key, vOpt->content);
    }
    return vOpt->content;
}

QString ArtifactManager::startLivePreview(const QString& artifactId)
{
    if (!m_db || artifactId.isEmpty()) return {};
    const auto recOpt = m_db->getArtifact(artifactId);
    if (!recOpt.has_value()) return {};
    const int ver = (artifactId == m_selectedArtifactId && m_viewingVersion > 0)
        ? m_viewingVersion
        : recOpt->currentVersion;
    const auto vOpt = m_db->getArtifactVersion(recOpt->id, ver);
    if (!vOpt.has_value()) return {};

    if (!m_previewServer.ensureStarted()) return {};
    PreviewArtifactPayload payload;
    payload.id = recOpt->id;
    payload.title = recOpt->title;
    payload.kind = recOpt->kind;
    payload.version = ver;
    payload.content = vOpt->content;
    m_previewServer.setArtifactPayload(payload);
    emit previewStateChanged();
    return m_previewServer.previewUrlFor(recOpt->id);
}

void ArtifactManager::openLivePreview(const QString& artifactId)
{
    const QString url = startLivePreview(artifactId);
    if (!url.isEmpty()) {
        ArtifactPreviewServer::openInAppWindow(url);
    }
}

void ArtifactManager::stopLivePreview()
{
    m_previewServer.stop();
}

QVariantMap ArtifactManager::exportCurrentArtifact(const QString& format, const QString& customFilename)
{
    if (m_selectedArtifactId.isEmpty() || !m_db) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), QStringLiteral("Nenhum artefato selecionado.")}};
    }
    const auto recOpt = m_db->getArtifact(m_selectedArtifactId);
    if (!recOpt.has_value()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), QStringLiteral("Artefato não encontrado.")}};
    }
    const int ver = m_viewingVersion > 0 ? m_viewingVersion : recOpt->currentVersion;
    const auto vOpt = m_db->getArtifactVersion(recOpt->id, ver);
    if (!vOpt.has_value()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), QStringLiteral("Versão não encontrada.")}};
    }

    const QString fname = customFilename.trimmed().isEmpty()
        ? (recOpt->title + QStringLiteral("_v%1").arg(ver))
        : customFilename.trimmed();
    const ExportResult res = m_exporter.exportFile(m_activeChatId,
                                                   fname,
                                                   format,
                                                   vOpt->content,
                                                   recOpt->title,
                                                   recOpt->kind);
    m_lastExportMessage = res.ok
        ? QStringLiteral("Exportado: %1 (%2)").arg(res.fileName, res.sizeText)
        : QStringLiteral("Erro ao exportar: %1").arg(res.message);
    emit exportNoticeChanged();

    return QVariantMap{
        {QStringLiteral("ok"), res.ok},
        {QStringLiteral("filePath"), res.filePath},
        {QStringLiteral("fileName"), res.fileName},
        {QStringLiteral("sizeBytes"), res.sizeBytes},
        {QStringLiteral("sizeText"), res.sizeText},
        {QStringLiteral("format"), res.format},
        {QStringLiteral("message"), res.message}
    };
}

void ArtifactManager::openExportedPath(const QString& path) const
{
    if (!m_platform || path.isEmpty()) return;
    m_platform->openExternalUrl(QUrl::fromLocalFile(path));
}

void ArtifactManager::openExportedFolder(const QString& path) const
{
    if (!m_platform || path.isEmpty()) return;
    const QFileInfo fi(path);
    const QString dir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    m_platform->openExternalUrl(QUrl::fromLocalFile(dir));
}

void ArtifactManager::clearExportNotice()
{
    if (!m_lastExportMessage.isEmpty()) {
        m_lastExportMessage.clear();
        emit exportNoticeChanged();
    }
}

void ArtifactManager::refreshProjectMarkdownFiles()
{
    m_projectMarkdownFiles.clear();
    m_projectReadmePath.clear();

    const QString rootDir = m_activeWorkingDir.trimmed();
    if (rootDir.isEmpty() || !QDir(rootDir).exists()) {
        emit projectMarkdownFilesChanged();
        return;
    }

    const QString cleanRoot = QDir::cleanPath(QFileInfo(rootDir).absoluteFilePath());
    static const QSet<QString> kSkipDirs = {
        QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral(".venv"),
        QStringLiteral("venv"), QStringLiteral("__pycache__"), QStringLiteral("dist"),
        QStringLiteral("target"), QStringLiteral("backups"), QStringLiteral("cache"),
        QStringLiteral(".gradle"), QStringLiteral(".idea"), QStringLiteral(".cache")
    };

    struct MdEntry {
        QString name;
        QString relPath;
        QString absPath;
        qint64 sizeBytes = 0;
        int priority = 50;
        bool isReadme = false;
        bool isSessionSummary = false;
    };

    QVector<MdEntry> found;
    QQueue<QPair<QString, int>> queue;
    queue.enqueue({cleanRoot, 0});

    constexpr int MaxDepth = 3;
    constexpr int MaxFiles = 60;

    while (!queue.isEmpty() && found.size() < MaxFiles) {
        const auto [curDir, depth] = queue.dequeue();
        QDir dir(curDir);
        const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Readable,
                                               QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& fi : entries) {
            if (found.size() >= MaxFiles) break;
            const QString fname = fi.fileName();
            if (fi.isDir()) {
                if (depth >= MaxDepth) continue;
                const QString low = fname.toLower();
                if (kSkipDirs.contains(low) || low.startsWith(QStringLiteral("build")) || low.startsWith(QLatin1Char('.'))) {
                    continue;
                }
                queue.enqueue({fi.absoluteFilePath(), depth + 1});
            } else if (fi.isFile() && isMarkdownFileName(fname)) {
                const QString abs = QDir::cleanPath(fi.absoluteFilePath());
                QString rel = abs;
                if (abs.startsWith(cleanRoot + QLatin1Char('/'))) {
                    rel = abs.mid(cleanRoot.size() + 1);
                }
                MdEntry e;
                e.name = fname;
                e.relPath = rel;
                e.absPath = abs;
                e.sizeBytes = fi.size();
                e.isReadme = isReadmeFileName(fname);
                e.isSessionSummary = (fname.compare(QStringLiteral("RESUMO_SESSAO.md"), Qt::CaseInsensitive) == 0);
                if (e.isReadme && depth == 0 && fname.compare(QStringLiteral("README.md"), Qt::CaseInsensitive) == 0) {
                    e.priority = 0;
                } else if (e.isReadme && depth == 0) {
                    e.priority = 1;
                } else if (e.isSessionSummary && depth == 0) {
                    e.priority = 2;
                } else if (depth == 0) {
                    e.priority = 10;
                } else if (e.isReadme) {
                    e.priority = 15;
                } else {
                    e.priority = 20 + depth;
                }
                found.append(e);
            }
        }
    }

    std::sort(found.begin(), found.end(), [](const MdEntry& a, const MdEntry& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        return a.relPath.compare(b.relPath, Qt::CaseInsensitive) < 0;
    });

    for (const auto& e : found) {
        if (m_projectReadmePath.isEmpty() && e.isReadme) {
            m_projectReadmePath = e.absPath;
        }
        m_projectMarkdownFiles.append(QVariantMap{
            {QStringLiteral("name"), e.name},
            {QStringLiteral("relPath"), e.relPath},
            {QStringLiteral("absPath"), e.absPath},
            {QStringLiteral("sizeText"), FileExporter::humanSize(e.sizeBytes)},
            {QStringLiteral("isReadme"), e.isReadme},
            {QStringLiteral("isSessionSummary"), e.isSessionSummary}
        });
    }

    emit projectMarkdownFilesChanged();
}

bool ArtifactManager::openMarkdownFile(const QString& pathOrRelative, const QString& baseDirOverride)
{
    if (m_activeChatId <= 0 || pathOrRelative.trimmed().isEmpty()) return false;
    QString raw = pathOrRelative.trimmed();
    // Strip optional markdown anchor (e.g. docs/GUIDE.md#section)
    const int hashIdx = raw.indexOf(QLatin1Char('#'));
    if (hashIdx > 0) raw = raw.left(hashIdx);
    const QUrl u(raw);
    if (u.isLocalFile()) raw = u.toLocalFile();

    QString absPath;
    if (QFileInfo(raw).isAbsolute()) {
        absPath = QDir::cleanPath(raw);
    } else {
        const QString base = !baseDirOverride.trimmed().isEmpty()
            ? baseDirOverride.trimmed()
            : (!m_activeWorkingDir.isEmpty() ? m_activeWorkingDir : resolveTargetDir(m_activeChatId));
        absPath = QDir::cleanPath(base + QLatin1Char('/') + raw);
    }

    const QFileInfo fi(absPath);
    if (!fi.exists() || !fi.isFile() || fi.size() > 4 * 1024 * 1024) {
        return false;
    }

    QFile f(absPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    const QString content = QString::fromUtf8(f.readAll());
    const auto op = syncMarkdownFileFromDisk(m_activeChatId,
                                             m_activeProjectId,
                                             fi.absoluteFilePath(),
                                             content,
                                             QStringLiteral("Aberto do disco"),
                                             true);
    return op.ok;
}

bool ArtifactManager::openProjectReadme()
{
    if (m_projectReadmePath.isEmpty()) {
        refreshProjectMarkdownFiles();
    }
    if (m_projectReadmePath.isEmpty()) return false;
    return openMarkdownFile(m_projectReadmePath);
}

bool ArtifactManager::reloadArtifactFromDisk(const QString& artifactId)
{
    if (!m_db || artifactId.trimmed().isEmpty()) return false;
    const auto recOpt = m_db->getArtifact(artifactId.trimmed());
    if (!recOpt.has_value() || recOpt->filePath.trimmed().isEmpty()) return false;

    const QFileInfo fi(recOpt->filePath);
    if (!fi.exists() || !fi.isFile()) {
        m_lastExportMessage = QStringLiteral("Arquivo não encontrado no disco: %1").arg(recOpt->filePath);
        emit exportNoticeChanged();
        return false;
    }

    QFile f(recOpt->filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    const QString diskContent = QString::fromUtf8(f.readAll());
    const auto op = syncMarkdownFileFromDisk(recOpt->chatId,
                                             recOpt->projectId,
                                             recOpt->filePath,
                                             diskContent,
                                             QStringLiteral("Recarregado do disco"),
                                             false);
    if (op.ok) {
        m_lastExportMessage = QStringLiteral("Recarregado do disco: %1").arg(fi.fileName());
        emit exportNoticeChanged();
    }
    return op.ok;
}

QVariantMap ArtifactManager::saveArtifactCopyAs(const QString& artifactId, const QString& destPathOrUrl)
{
    if (!m_db || artifactId.trimmed().isEmpty() || destPathOrUrl.trimmed().isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), QStringLiteral("Parâmetros inválidos.")}};
    }
    const auto recOpt = m_db->getArtifact(artifactId.trimmed());
    if (!recOpt.has_value()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), QStringLiteral("Artefato não encontrado.")}};
    }
    const int ver = (artifactId == m_selectedArtifactId && m_viewingVersion > 0)
        ? m_viewingVersion
        : recOpt->currentVersion;
    const auto vOpt = m_db->getArtifactVersion(recOpt->id, ver);
    if (!vOpt.has_value()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), QStringLiteral("Versão não encontrada.")}};
    }

    QString dest = destPathOrUrl.trimmed();
    const QUrl u(dest);
    if (u.isLocalFile()) dest = u.toLocalFile();
    else if (dest.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        dest = QUrl::fromPercentEncoding(dest.mid(7).toUtf8());
    }

    QString err;
    if (!writeTextFileAtomic(dest, vOpt->content, &err)) {
        m_lastExportMessage = QStringLiteral("Erro ao salvar cópia: %1").arg(err);
        emit exportNoticeChanged();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("message"), err}};
    }

    const QFileInfo fi(dest);
    m_lastExportMessage = QStringLiteral("Salvo em: %1 (%2)").arg(fi.fileName(), FileExporter::humanSize(fi.size()));
    emit exportNoticeChanged();
    return QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("filePath"), fi.absoluteFilePath()},
        {QStringLiteral("fileName"), fi.fileName()},
        {QStringLiteral("message"), m_lastExportMessage}
    };
}

void ArtifactManager::refreshCurrentArtifactState()
{
    m_currentArtifact.clear();
    m_currentDiffLines.clear();
    m_diffAdded = 0;
    m_diffRemoved = 0;

    if (!m_db || m_selectedArtifactId.isEmpty()) {
        emit currentArtifactChanged();
        return;
    }

    const auto recOpt = m_db->getArtifact(m_selectedArtifactId);
    if (!recOpt.has_value()) {
        emit currentArtifactChanged();
        return;
    }

    const auto versions = m_db->listArtifactVersions(recOpt->id);
    if (m_viewingVersion <= 0 || m_viewingVersion > recOpt->currentVersion) {
        m_viewingVersion = recOpt->currentVersion;
    }

    QString content;
    QString prevContent;
    QString summary;
    QVariantList versionList;
    for (const auto& v : versions) {
        versionList.append(QVariantMap{
            {QStringLiteral("version"), v.version},
            {QStringLiteral("summary"), v.summary},
            {QStringLiteral("createdAt"), v.createdAt}
        });
        if (v.version == m_viewingVersion) {
            content = v.content;
            summary = v.summary;
        }
        if (v.version == m_viewingVersion - 1) {
            prevContent = v.content;
        }
    }

    if (recOpt->kind == QStringLiteral("svg")) {
        QMutexLocker lock(&m_svgMutex);
        m_svgCache.insert(QStringLiteral("%1|%2").arg(recOpt->id).arg(m_viewingVersion), content);
        ++m_svgRevision;
    }

    const DiffResult diff = DiffUtil::computeLineDiff(prevContent, content);
    m_currentDiffLines = diff.toVariantList();
    m_diffAdded = diff.addedLines;
    m_diffRemoved = diff.removedLines;

    const QString baseDir = !recOpt->filePath.isEmpty()
        ? QFileInfo(recOpt->filePath).absolutePath()
        : m_activeWorkingDir;

    m_currentArtifact = QVariantMap{
        {QStringLiteral("id"), recOpt->id},
        {QStringLiteral("chatId"), static_cast<qint64>(recOpt->chatId)},
        {QStringLiteral("title"), recOpt->title},
        {QStringLiteral("kind"), recOpt->kind},
        {QStringLiteral("language"), recOpt->language},
        {QStringLiteral("filePath"), recOpt->filePath},
        {QStringLiteral("displayPath"), compactDisplayPath(recOpt->filePath)},
        {QStringLiteral("isSessionSummary"), recOpt->isSessionSummary},
        {QStringLiteral("isReadme"), isReadmeFileName(recOpt->filePath)},
        {QStringLiteral("baseDir"), baseDir},
        {QStringLiteral("currentVersion"), recOpt->currentVersion},
        {QStringLiteral("viewingVersion"), m_viewingVersion},
        {QStringLiteral("content"), content},
        {QStringLiteral("summary"), summary},
        {QStringLiteral("versions"), versionList}
    };

    emit currentArtifactChanged();
}

void ArtifactManager::syncPreviewServerIfActive(const QString& artifactId)
{
    if (!m_previewServer.isRunning() || !m_db || artifactId.isEmpty()) return;
    const auto recOpt = m_db->getArtifact(artifactId);
    if (!recOpt.has_value()) return;
    if (recOpt->kind != QStringLiteral("html") && recOpt->kind != QStringLiteral("react")) return;

    const int ver = (artifactId == m_selectedArtifactId && m_viewingVersion > 0)
        ? m_viewingVersion
        : recOpt->currentVersion;
    const auto vOpt = m_db->getArtifactVersion(recOpt->id, ver);
    if (!vOpt.has_value()) return;

    PreviewArtifactPayload payload;
    payload.id = recOpt->id;
    payload.title = recOpt->title;
    payload.kind = recOpt->kind;
    payload.version = ver;
    payload.content = vOpt->content;
    m_previewServer.setArtifactPayload(payload);
    m_previewServer.notifyReload(recOpt->id, ver);
    emit previewStateChanged();
}

} // namespace dfdx
