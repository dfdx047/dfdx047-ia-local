// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/ActivityTracker.h"
#include "core/DiffUtil.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

namespace dfdx {

namespace {
constexpr int MaxPersistedTimeline = 80;
constexpr int MaxPersistedOutputChars = 8192;
constexpr int MaxPersistedDiffLines = 400;

QString clipText(const QString& s, int maxChars)
{
    if (s.size() <= maxChars) return s;
    return s.left(maxChars) + QStringLiteral("\n[... truncado ...]");
}

bool isTrackedFileTool(const QString& name)
{
    return name == QStringLiteral("read_file")
        || name == QStringLiteral("write_file")
        || name == QStringLiteral("edit_file")
        || name == QStringLiteral("search_text");
}

bool isCodeActivityTool(const QString& name)
{
    return name == QStringLiteral("read_file")
        || name == QStringLiteral("write_file")
        || name == QStringLiteral("edit_file")
        || name == QStringLiteral("list_dir")
        || name == QStringLiteral("search_text")
        || name == QStringLiteral("run_shell")
        || name == QStringLiteral("web_search")
        || name == QStringLiteral("fetch_webpage");
}
} // namespace

ActivityTracker::ActivityTracker(Database* db, PlatformBridge* platform, QObject* parent)
    : QObject(parent)
    , m_db(db)
    , m_platform(platform)
{
}

QString ActivityTracker::compactDisplayPath(const QString& absPath, const QString& workingDir) const
{
    if (absPath.isEmpty()) return {};
    const QString cleanAbs = QDir::cleanPath(absPath);
    const QString wd = workingDir.trimmed().isEmpty() ? m_workingDir.trimmed() : workingDir.trimmed();
    if (!wd.isEmpty()) {
        const QString cleanWd = QDir::cleanPath(wd);
        if (cleanAbs.startsWith(cleanWd + QLatin1Char('/'))) {
            return cleanAbs.mid(cleanWd.size() + 1);
        }
    }
    const QString home = QDir::homePath();
    if (!home.isEmpty() && cleanAbs.startsWith(home + QLatin1Char('/'))) {
        return QStringLiteral("~/") + cleanAbs.mid(home.size() + 1);
    }
    return cleanAbs;
}

QString ActivityTracker::formatLiveVerb(const QString& toolName, const QString& target) const
{
    if (toolName == QStringLiteral("read_file")) {
        return target.isEmpty() ? QStringLiteral("Lendo arquivo...") : QStringLiteral("Lendo %1...").arg(target);
    }
    if (toolName == QStringLiteral("edit_file")) {
        return target.isEmpty() ? QStringLiteral("Editando arquivo...") : QStringLiteral("Editando %1...").arg(target);
    }
    if (toolName == QStringLiteral("write_file")) {
        return target.isEmpty() ? QStringLiteral("Gravando arquivo...") : QStringLiteral("Gravando %1...").arg(target);
    }
    if (toolName == QStringLiteral("list_dir")) {
        return target.isEmpty() ? QStringLiteral("Listando diretório...") : QStringLiteral("Listando %1...").arg(target);
    }
    if (toolName == QStringLiteral("search_text")) {
        return target.isEmpty() ? QStringLiteral("Buscando no código...") : QStringLiteral("Buscando \"%1\"...").arg(target.left(48));
    }
    if (toolName == QStringLiteral("run_shell")) {
        return target.isEmpty() ? QStringLiteral("Executando comando shell...") : QStringLiteral("Executando: %1").arg(target.left(64));
    }
    if (toolName == QStringLiteral("web_search")) {
        return QStringLiteral("Pesquisando na web: %1").arg(target.left(54));
    }
    if (toolName == QStringLiteral("fetch_webpage")) {
        return QStringLiteral("Lendo página web...");
    }
    return QStringLiteral("Executando %1...").arg(toolName);
}

void ActivityTracker::setActiveChat(qint64 chatId, const QString& workingDir)
{
    m_chatId = chatId;
    m_workingDir = workingDir;
    m_isRunning = false;
    m_liveStatusText.clear();
    m_pendingApproval.clear();
    m_fileEntries.clear();
    m_fileIndex.clear();
    m_timeline.clear();
    m_selectedFilePath.clear();

    if (chatId > 0) {
        loadFromDb(chatId);
    }
    rebuildExposedLists();
    emit selectedFileChanged();
}

void ActivityTracker::onToolStarted(const QString& toolCallId,
                                    const QString& toolName,
                                    const QString& argumentsJson,
                                    const QString& workingDir,
                                    const QString& resolvedPath,
                                    const QString& beforeContent)
{
    if (!isCodeActivityTool(toolName)) return;
    if (!workingDir.isEmpty()) m_workingDir = workingDir;

    const QJsonObject args = QJsonDocument::fromJson(argumentsJson.toUtf8()).object();
    QString target;
    if (!resolvedPath.isEmpty()) {
        target = compactDisplayPath(resolvedPath, workingDir);
    } else if (toolName == QStringLiteral("run_shell")) {
        target = args.value(QStringLiteral("command")).toString().simplified();
    } else if (toolName == QStringLiteral("search_text")) {
        target = args.value(QStringLiteral("pattern")).toString();
    } else if (toolName == QStringLiteral("web_search")) {
        target = args.value(QStringLiteral("query")).toString();
    } else if (toolName == QStringLiteral("fetch_webpage")) {
        target = args.value(QStringLiteral("url")).toString();
    } else {
        target = args.value(QStringLiteral("path")).toString();
    }

    m_isRunning = true;
    m_liveStatusText = formatLiveVerb(toolName, target);
    if (m_pendingApproval.value(QStringLiteral("toolCallId")).toString() == toolCallId) {
        m_pendingApproval.clear();
    }

    // Snapshot baseline content for write/edit if caller already supplied it;
    // otherwise onToolFinished populates the exact baseline read off the GUI thread.
    if ((toolName == QStringLiteral("write_file") || toolName == QStringLiteral("edit_file"))
        && !resolvedPath.isEmpty() && !beforeContent.isEmpty()) {
        const QString clean = QDir::cleanPath(resolvedPath);
        if (!m_fileIndex.contains(clean)) {
            FileEntry entry;
            entry.path = clean;
            entry.displayPath = compactDisplayPath(clean, workingDir);
            entry.status = QStringLiteral("read");
            entry.hasBaseline = true;
            entry.baselineContent = beforeContent;
            entry.existedOriginally = QFileInfo::exists(clean);
            m_fileIndex.insert(clean, m_fileEntries.size());
            m_fileEntries.append(entry);
        } else {
            auto& entry = m_fileEntries[m_fileIndex.value(clean)];
            if (!entry.hasBaseline) {
                entry.hasBaseline = true;
                entry.baselineContent = beforeContent;
                entry.existedOriginally = QFileInfo::exists(clean);
            }
        }
    }

    // Update or append timeline entry
    bool updatedExisting = false;
    for (int i = m_timeline.size() - 1; i >= 0; --i) {
        QVariantMap row = m_timeline.at(i).toMap();
        if (row.value(QStringLiteral("id")).toString() == toolCallId) {
            row.insert(QStringLiteral("status"), QStringLiteral("running"));
            row.insert(QStringLiteral("summary"), m_liveStatusText);
            m_timeline[i] = row;
            updatedExisting = true;
            break;
        }
    }
    if (!updatedExisting) {
        m_timeline.append(QVariantMap{
            {QStringLiteral("id"), toolCallId},
            {QStringLiteral("toolName"), toolName},
            {QStringLiteral("target"), target},
            {QStringLiteral("status"), QStringLiteral("running")},
            {QStringLiteral("durationMs"), static_cast<qint64>(0)},
            {QStringLiteral("summary"), m_liveStatusText},
            {QStringLiteral("output"), QString()},
            {QStringLiteral("argumentsJson"), argumentsJson},
            {QStringLiteral("resolvedPath"), resolvedPath}
        });
    }

    rebuildExposedLists();
    emit liveCodeActivityOccurred();
}

void ActivityTracker::onToolAwaitingApproval(const QString& toolCallId,
                                             const QString& toolName,
                                             const QString& argumentsJson,
                                             const QString& workingDir,
                                             const QString& resolvedPath,
                                             const QString& beforeContent,
                                             const QString& proposedAfterContent)
{
    if (!workingDir.isEmpty()) m_workingDir = workingDir;
    const QJsonObject args = QJsonDocument::fromJson(argumentsJson.toUtf8()).object();

    QString target;
    QString proposedCmd;
    QVariantList diffLines;
    int added = 0;
    int removed = 0;

    if (toolName == QStringLiteral("run_shell")) {
        proposedCmd = args.value(QStringLiteral("command")).toString();
        target = proposedCmd.simplified().left(80);
    } else if (!resolvedPath.isEmpty()) {
        target = compactDisplayPath(resolvedPath, workingDir);
        const DiffResult diff = DiffUtil::computeLineDiff(beforeContent, proposedAfterContent);
        diffLines = diff.toVariantList();
        added = diff.addedLines;
        removed = diff.removedLines;
    }

    m_isRunning = true;
    m_liveStatusText = QStringLiteral("Aguardando aprovação: %1").arg(toolName);
    m_pendingApproval = QVariantMap{
        {QStringLiteral("toolCallId"), toolCallId},
        {QStringLiteral("toolName"), toolName},
        {QStringLiteral("target"), target},
        {QStringLiteral("resolvedPath"), resolvedPath},
        {QStringLiteral("proposedCommand"), proposedCmd},
        {QStringLiteral("diffLines"), diffLines},
        {QStringLiteral("added"), added},
        {QStringLiteral("removed"), removed},
        {QStringLiteral("argumentsJson"), argumentsJson}
    };

    bool updatedExisting = false;
    for (int i = m_timeline.size() - 1; i >= 0; --i) {
        QVariantMap row = m_timeline.at(i).toMap();
        if (row.value(QStringLiteral("id")).toString() == toolCallId) {
            row.insert(QStringLiteral("status"), QStringLiteral("awaiting_approval"));
            row.insert(QStringLiteral("summary"), QStringLiteral("Aguardando aprovação do usuário"));
            m_timeline[i] = row;
            updatedExisting = true;
            break;
        }
    }
    if (!updatedExisting) {
        m_timeline.append(QVariantMap{
            {QStringLiteral("id"), toolCallId},
            {QStringLiteral("toolName"), toolName},
            {QStringLiteral("target"), target},
            {QStringLiteral("status"), QStringLiteral("awaiting_approval")},
            {QStringLiteral("durationMs"), static_cast<qint64>(0)},
            {QStringLiteral("summary"), QStringLiteral("Aguardando aprovação do usuário")},
            {QStringLiteral("output"), QString()},
            {QStringLiteral("argumentsJson"), argumentsJson},
            {QStringLiteral("resolvedPath"), resolvedPath}
        });
    }

    rebuildExposedLists();
    emit liveCodeActivityOccurred();
}

void ActivityTracker::onToolFinished(const QString& toolCallId,
                                     const QString& toolName,
                                     const QString& argumentsJson,
                                     const QString& status,
                                     const QString& summary,
                                     const QString& output,
                                     qint64 durationMs,
                                     const QString& workingDir,
                                     const QString& resolvedPath,
                                     bool existedBefore,
                                     const QString& beforeContent,
                                     const QString& afterContent)
{
    if (!isCodeActivityTool(toolName)) return;
    if (!workingDir.isEmpty()) m_workingDir = workingDir;

    if (m_pendingApproval.value(QStringLiteral("toolCallId")).toString() == toolCallId) {
        m_pendingApproval.clear();
    }

    const QJsonObject args = QJsonDocument::fromJson(argumentsJson.toUtf8()).object();
    QString target;
    if (!resolvedPath.isEmpty()) {
        target = compactDisplayPath(resolvedPath, workingDir);
    } else if (toolName == QStringLiteral("run_shell")) {
        target = args.value(QStringLiteral("command")).toString().simplified();
    } else if (toolName == QStringLiteral("search_text")) {
        target = args.value(QStringLiteral("pattern")).toString();
    } else if (toolName == QStringLiteral("web_search")) {
        target = args.value(QStringLiteral("query")).toString();
    } else if (toolName == QStringLiteral("fetch_webpage")) {
        target = args.value(QStringLiteral("url")).toString();
    } else {
        target = args.value(QStringLiteral("path")).toString();
    }

    // Update touched files map for file tools when execution succeeded
    if (status == QStringLiteral("done") && isTrackedFileTool(toolName)) {
        const QString clean = !resolvedPath.isEmpty() ? QDir::cleanPath(resolvedPath) : QString();
        const bool isFile = !clean.isEmpty() && (toolName != QStringLiteral("search_text") || QFileInfo(clean).isFile());
        if (isFile) {
            int idx = m_fileIndex.value(clean, -1);
            if (idx < 0) {
                FileEntry entry;
                entry.path = clean;
                entry.displayPath = compactDisplayPath(clean, workingDir);
                entry.status = QStringLiteral("read");
                entry.existedOriginally = existedBefore;
                idx = m_fileEntries.size();
                m_fileIndex.insert(clean, idx);
                m_fileEntries.append(entry);
            }
            auto& entry = m_fileEntries[idx];
            entry.displayPath = compactDisplayPath(clean, workingDir);

            if (toolName == QStringLiteral("write_file") || toolName == QStringLiteral("edit_file")) {
                if (!entry.hasBaseline) {
                    entry.hasBaseline = true;
                    entry.baselineContent = beforeContent;
                    entry.existedOriginally = existedBefore;
                }
                entry.status = entry.existedOriginally ? QStringLiteral("modified") : QStringLiteral("created");
                const DiffResult diff = DiffUtil::computeLineDiff(entry.baselineContent, afterContent);
                entry.added = diff.addedLines;
                entry.removed = diff.removedLines;
                entry.diffLines = diff.toVariantList();
                entry.unifiedDiff = diff.unifiedText;

                // Auto-select most recently modified/created file if none selected yet
                if (m_selectedFilePath.isEmpty() || m_selectedFilePath == entry.path) {
                    m_selectedFilePath = entry.path;
                }
            }
        }
    }

    // Update timeline item
    bool updated = false;
    for (int i = m_timeline.size() - 1; i >= 0; --i) {
        QVariantMap row = m_timeline.at(i).toMap();
        if (row.value(QStringLiteral("id")).toString() == toolCallId) {
            row.insert(QStringLiteral("status"), status);
            row.insert(QStringLiteral("summary"), summary);
            row.insert(QStringLiteral("output"), clipText(output, MaxPersistedOutputChars));
            row.insert(QStringLiteral("durationMs"), durationMs);
            m_timeline[i] = row;
            updated = true;
            break;
        }
    }
    if (!updated) {
        m_timeline.append(QVariantMap{
            {QStringLiteral("id"), toolCallId},
            {QStringLiteral("toolName"), toolName},
            {QStringLiteral("target"), target},
            {QStringLiteral("status"), status},
            {QStringLiteral("durationMs"), durationMs},
            {QStringLiteral("summary"), summary},
            {QStringLiteral("output"), clipText(output, MaxPersistedOutputChars)},
            {QStringLiteral("argumentsJson"), argumentsJson},
            {QStringLiteral("resolvedPath"), resolvedPath}
        });
    }
    while (m_timeline.size() > MaxPersistedTimeline) {
        m_timeline.removeFirst();
    }

    rebuildExposedLists();
    emit selectedFileChanged();
    persistToDb();
}

void ActivityTracker::setAgentIdle()
{
    m_isRunning = false;
    m_liveStatusText.clear();
    m_pendingApproval.clear();
    rebuildExposedLists();
}

void ActivityTracker::selectFile(const QString& path)
{
    if (m_selectedFilePath == path) return;
    m_selectedFilePath = path;
    emit selectedFileChanged();
}

void ActivityTracker::clearSelection()
{
    if (m_selectedFilePath.isEmpty()) return;
    m_selectedFilePath.clear();
    emit selectedFileChanged();
}

QVariantMap ActivityTracker::selectedFile() const
{
    if (m_selectedFilePath.isEmpty()) return {};
    const int idx = m_fileIndex.value(m_selectedFilePath, -1);
    if (idx < 0 || idx >= m_fileEntries.size()) return {};
    const auto& e = m_fileEntries.at(idx);
    return QVariantMap{
        {QStringLiteral("path"), e.path},
        {QStringLiteral("displayPath"), e.displayPath},
        {QStringLiteral("status"), e.status},
        {QStringLiteral("added"), e.added},
        {QStringLiteral("removed"), e.removed},
        {QStringLiteral("diffLines"), e.diffLines},
        {QStringLiteral("unifiedDiff"), e.unifiedDiff}
    };
}

QString ActivityTracker::readCurrentFileContent(const QString& path) const
{
    if (path.isEmpty()) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QStringLiteral("[Arquivo não disponível: %1]").arg(f.errorString());
    }
    constexpr qint64 MaxPreviewBytes = 256 * 1024;
    const QByteArray data = f.read(MaxPreviewBytes);
    QString text = QString::fromUtf8(data);
    if (f.size() > MaxPreviewBytes) {
        text += QStringLiteral("\n\n[... arquivo truncado em 256 KiB para prévia ...]");
    }
    return text;
}

void ActivityTracker::openFileExternal(const QString& path) const
{
    if (!m_platform || path.isEmpty()) return;
    m_platform->openExternalUrl(QUrl::fromLocalFile(path));
}

void ActivityTracker::openFolderExternal(const QString& path) const
{
    if (!m_platform || path.isEmpty()) return;
    const QFileInfo fi(path);
    const QString dirPath = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    m_platform->openExternalUrl(QUrl::fromLocalFile(dirPath));
}

void ActivityTracker::clearCurrentChat()
{
    m_fileEntries.clear();
    m_fileIndex.clear();
    m_timeline.clear();
    m_selectedFilePath.clear();
    m_pendingApproval.clear();
    m_isRunning = false;
    m_liveStatusText.clear();
    if (m_db && m_chatId > 0) {
        m_db->clearChatActivity(m_chatId);
    }
    rebuildExposedLists();
    emit selectedFileChanged();
}

void ActivityTracker::rebuildExposedLists()
{
    m_files.clear();
    m_totalAdded = 0;
    m_totalRemoved = 0;
    m_modifiedFileCount = 0;

    // Sort modified/created files first, then read files
    QVector<int> order;
    order.reserve(m_fileEntries.size());
    for (int i = 0; i < m_fileEntries.size(); ++i) {
        if (m_fileEntries[i].status != QStringLiteral("read")) order.append(i);
    }
    for (int i = 0; i < m_fileEntries.size(); ++i) {
        if (m_fileEntries[i].status == QStringLiteral("read")) order.append(i);
    }

    for (int i : order) {
        const auto& e = m_fileEntries.at(i);
        if (e.status == QStringLiteral("modified") || e.status == QStringLiteral("created")) {
            ++m_modifiedFileCount;
            m_totalAdded += e.added;
            m_totalRemoved += e.removed;
        }
        m_files.append(QVariantMap{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("displayPath"), e.displayPath},
            {QStringLiteral("status"), e.status},
            {QStringLiteral("added"), e.added},
            {QStringLiteral("removed"), e.removed},
            {QStringLiteral("diffLines"), e.diffLines},
            {QStringLiteral("unifiedDiff"), e.unifiedDiff}
        });
    }

    if (m_modifiedFileCount > 0) {
        m_summaryText = QStringLiteral("%1 %2 · +%3 / -%4 linhas")
                            .arg(m_modifiedFileCount)
                            .arg(m_modifiedFileCount == 1 ? QStringLiteral("arquivo alterado") : QStringLiteral("arquivos alterados"))
                            .arg(m_totalAdded)
                            .arg(m_totalRemoved);
    } else if (!m_fileEntries.isEmpty()) {
        m_summaryText = QStringLiteral("%1 %2")
                            .arg(m_fileEntries.size())
                            .arg(m_fileEntries.size() == 1 ? QStringLiteral("arquivo inspecionado") : QStringLiteral("arquivos inspecionados"));
    } else if (!m_timeline.isEmpty()) {
        m_summaryText = QStringLiteral("%1 %2")
                            .arg(m_timeline.size())
                            .arg(m_timeline.size() == 1 ? QStringLiteral("ação executada") : QStringLiteral("ações executadas"));
    } else {
        m_summaryText = QStringLiteral("Nenhuma atividade de código neste chat");
    }

    emit activityChanged();
}

void ActivityTracker::persistToDb()
{
    if (!m_db || m_chatId <= 0) return;

    QJsonArray filesArr;
    for (const auto& e : m_fileEntries) {
        QJsonArray diffArr;
        const int limit = qMin(e.diffLines.size(), MaxPersistedDiffLines);
        for (int i = 0; i < limit; ++i) {
            diffArr.append(QJsonObject::fromVariantMap(e.diffLines.at(i).toMap()));
        }
        filesArr.append(QJsonObject{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("displayPath"), e.displayPath},
            {QStringLiteral("status"), e.status},
            {QStringLiteral("added"), e.added},
            {QStringLiteral("removed"), e.removed},
            {QStringLiteral("diffLines"), diffArr},
            {QStringLiteral("unifiedDiff"), clipText(e.unifiedDiff, 16384)}
        });
    }

    QJsonArray tlArr;
    for (const auto& item : m_timeline) {
        tlArr.append(QJsonObject::fromVariantMap(item.toMap()));
    }

    ChatActivityRecord rec;
    rec.chatId = m_chatId;
    rec.filesJson = QString::fromUtf8(QJsonDocument(filesArr).toJson(QJsonDocument::Compact));
    rec.timelineJson = QString::fromUtf8(QJsonDocument(tlArr).toJson(QJsonDocument::Compact));
    m_db->saveChatActivity(rec);
}

void ActivityTracker::loadFromDb(qint64 chatId)
{
    if (!m_db || chatId <= 0) return;
    const auto recOpt = m_db->getChatActivity(chatId);
    if (!recOpt.has_value()) return;

    const QJsonArray filesArr = QJsonDocument::fromJson(recOpt->filesJson.toUtf8()).array();
    for (const auto& val : filesArr) {
        const QJsonObject o = val.toObject();
        FileEntry e;
        e.path = o.value(QStringLiteral("path")).toString();
        if (e.path.isEmpty()) continue;
        e.displayPath = o.value(QStringLiteral("displayPath")).toString();
        e.status = o.value(QStringLiteral("status")).toString(QStringLiteral("read"));
        e.added = o.value(QStringLiteral("added")).toInt(0);
        e.removed = o.value(QStringLiteral("removed")).toInt(0);
        e.unifiedDiff = o.value(QStringLiteral("unifiedDiff")).toString();
        const QJsonArray dArr = o.value(QStringLiteral("diffLines")).toArray();
        for (const auto& dv : dArr) {
            e.diffLines.append(dv.toObject().toVariantMap());
        }
        m_fileIndex.insert(e.path, m_fileEntries.size());
        m_fileEntries.append(e);
    }

    const QJsonArray tlArr = QJsonDocument::fromJson(recOpt->timelineJson.toUtf8()).array();
    for (const auto& val : tlArr) {
        m_timeline.append(val.toObject().toVariantMap());
    }
}

} // namespace dfdx
