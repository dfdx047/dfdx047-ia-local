// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/BackupManager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QVariantMap>

namespace dfdx {

BackupManager::BackupManager(AppSettings* settings,
                             Database* db,
                             MemoryManager* memory,
                             QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
    , m_memory(memory)
{
    refreshBackups();
    loadRoadmap();
}

void BackupManager::refreshBackups()
{
    m_backups.clear();
    QDir dir(m_settings->backupsDir());
    if (dir.exists()) {
        const auto files = dir.entryInfoList({QStringLiteral("*.tar.zst")}, QDir::Files, QDir::Time);
        for (const auto& fi : files) {
            const bool hasSha = QFileInfo::exists(fi.absoluteFilePath() + QStringLiteral(".sha256"));
            m_backups.append(QVariantMap{
                {QStringLiteral("name"), fi.fileName()},
                {QStringLiteral("path"), fi.absoluteFilePath()},
                {QStringLiteral("sizeMiB"), static_cast<double>(fi.size()) / (1024.0 * 1024.0)},
                {QStringLiteral("sizeKiB"), static_cast<double>(fi.size()) / 1024.0},
                {QStringLiteral("date"), fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))},
                {QStringLiteral("hasSha256"), hasSha}
            });
        }
    }
    emit backupsChanged();
}

void BackupManager::backupNow()
{
    if (m_busy) return;
    const QString script = m_settings->repoDir() + QStringLiteral("/scripts/backup-dfdx047.sh");
    if (!QFileInfo::exists(script)) {
        m_statusMessage = QStringLiteral("Script não encontrado: %1").arg(script);
        emit statusChanged();
        return;
    }

    m_memory->syncMarkdownExports();
    m_settings->save();

    m_busy = true;
    emit busyChanged();
    m_statusMessage = QStringLiteral("Gerando backup .tar.zst + SHA-256...");
    emit statusChanged();

    auto* proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        m_busy = false;
        emit busyChanged();
        m_statusMessage = (code == 0)
            ? (out.isEmpty() ? QStringLiteral("Backup concluído com sucesso.") : out.section(QLatin1Char('\n'), -1))
            : QStringLiteral("Falha no backup (código %1): %2").arg(code).arg(out);
        emit statusChanged();
        refreshBackups();
    });

    QStringList args{m_settings->dataDir(), m_settings->repoDir(), m_settings->backupsDir()};
    if (!m_settings->backupMirrorDir().trimmed().isEmpty()) {
        args << m_settings->backupMirrorDir().trimmed();
    }
    proc->start(QStringLiteral("/bin/bash"), QStringList{script} + args);
}

void BackupManager::restoreBackup(const QString& archivePath)
{
    if (m_busy || archivePath.isEmpty()) return;
    const QString script = m_settings->repoDir() + QStringLiteral("/scripts/restore-dfdx047.sh");
    if (!QFileInfo::exists(script)) {
        m_statusMessage = QStringLiteral("Script restore-dfdx047.sh não encontrado.");
        emit statusChanged();
        return;
    }

    m_busy = true;
    emit busyChanged();
    m_statusMessage = QStringLiteral("Validando SHA-256 e restaurando backup...");
    emit statusChanged();

    // Safely close SQLite before overwriting db file
    m_db->close();

    auto* proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();

        m_db->open(m_settings->databasePath());
        m_settings->load();
        loadRoadmap();

        m_busy = false;
        emit busyChanged();
        m_statusMessage = (code == 0)
            ? QStringLiteral("Backup restaurado e banco recarregado com sucesso!")
            : QStringLiteral("Falha ao restaurar (código %1): %2").arg(code).arg(out);
        emit statusChanged();
        if (code == 0) {
            emit dataRestored();
        }
    });

    proc->start(QStringLiteral("/bin/bash"), {script, archivePath, m_settings->dataDir(), m_settings->repoDir()});
}

void BackupManager::loadRoadmap()
{
    QFile f(m_settings->repoDir() + QStringLiteral("/docs/ROADMAP_IDEAS.md"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_roadmapText = QString::fromUtf8(f.readAll());
        emit roadmapChanged();
    }
}

void BackupManager::saveRoadmap(const QString& fullMarkdown)
{
    const QString path = m_settings->repoDir() + QStringLiteral("/docs/ROADMAP_IDEAS.md");
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(fullMarkdown.toUtf8());
        if (f.commit()) {
            m_roadmapText = fullMarkdown;
            m_statusMessage = QStringLiteral("ROADMAP_IDEAS.md atualizado.");
            emit roadmapChanged();
            emit statusChanged();
        }
    }
}

void BackupManager::appendIdea(const QString& title, const QString& details)
{
    const QString t = title.trimmed();
    if (t.isEmpty()) return;
    QString updated = m_roadmapText;
    if (!updated.endsWith(QLatin1Char('\n'))) updated += QLatin1Char('\n');
    const QString date = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd"));
    updated += QStringLiteral("- [ ] **%1** *(%2)*%3\n")
                   .arg(t, date, details.trimmed().isEmpty() ? QString() : QStringLiteral(": ") + details.trimmed());
    saveRoadmap(updated);
}

} // namespace dfdx
