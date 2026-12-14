#include "server/UpdateManager.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

namespace dfdx {

UpdateManager::UpdateManager(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    connect(m_settings, &AppSettings::settingsChanged, this, &UpdateManager::syncAutoCheckTimer);
    connect(&m_periodicTimer, &QTimer::timeout, this, &UpdateManager::checkBasaltUpdates);

    refreshLocalInfo();
    syncAutoCheckTimer();
}

void UpdateManager::syncAutoCheckTimer()
{
    if (m_settings->autoCheckUpdates()) {
        if (!m_periodicTimer.isActive()) {
            m_periodicTimer.start(6 * 3600 * 1000); // every 6 hours
        }
    } else {
        m_periodicTimer.stop();
    }
}

QString UpdateManager::readGitHead(const QString& repoPath) const
{
    QProcess p;
    p.start(QStringLiteral("git"), {QStringLiteral("-C"), repoPath, QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%h|%s")});
    if (!p.waitForFinished(2000) || p.exitCode() != 0) {
        return QString();
    }
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

void UpdateManager::refreshLocalInfo()
{
    const QString basaltHead = readGitHead(m_settings->basaltRepoDir());
    if (!basaltHead.isEmpty()) {
        m_basaltCommit = basaltHead.section(QLatin1Char('|'), 0, 0);
        m_basaltCommitTitle = basaltHead.section(QLatin1Char('|'), 1);
    }

    QFile stFile(m_settings->configsDir() + QStringLiteral("/update_state.json"));
    if (stFile.open(QIODevice::ReadOnly)) {
        const auto obj = QJsonDocument::fromJson(stFile.readAll()).object();
        m_lastCheckedAt = obj.value(QStringLiteral("updated_at")).toString();
        if (m_basaltCommit.isEmpty()) {
            m_basaltCommit = obj.value(QStringLiteral("engine")).toObject().value(QStringLiteral("local_sha")).toString().left(9);
            m_basaltCommitTitle = obj.value(QStringLiteral("engine")).toObject().value(QStringLiteral("local_title")).toString();
        }
    }

    const QString appHead = readGitHead(m_settings->repoDir());
    m_appCommit = appHead.isEmpty() ? QStringLiteral("local") : appHead;

    QFile chFile(m_settings->repoDir() + QStringLiteral("/docs/CHANGELOG.md"));
    if (chFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_changelogText = QString::fromUtf8(chFile.readAll());
    }

    emit stateChanged();
}

void UpdateManager::appendLog(const QString& text)
{
    m_liveLog += text;
    if (m_liveLog.size() > 65536) {
        m_liveLog = m_liveLog.right(49152);
    }
    emit logChanged();
}

void UpdateManager::clearLog()
{
    m_liveLog.clear();
    emit logChanged();
}

void UpdateManager::checkBasaltUpdates()
{
    if (m_busy) return;
    const QString py = m_settings->venvPythonPath();
    const QString watcher = m_settings->scriptsDir() + QStringLiteral("/basalt_watch_updates.py");
    if (!QFileInfo::exists(py) || !QFileInfo::exists(watcher)) {
        appendLog(QStringLiteral("[DFDX047] basalt_watch_updates.py ou .venv não encontrados.\n"));
        return;
    }

    m_busy = true;
    emit busyChanged();
    appendLog(QStringLiteral("[DFDX047] Verificando atualizações do Basalt-Ada e Hugging Face...\n"));

    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        const QByteArray out = m_proc->readAllStandardOutput();
        const QByteArray err = m_proc->readAllStandardError();
        m_proc->deleteLater();
        m_proc = nullptr;
        m_busy = false;
        emit busyChanged();

        if (code != 0) {
            appendLog(QStringLiteral("[Erro] Verificação retornou código %1: %2\n").arg(code).arg(QString::fromUtf8(err)));
            return;
        }

        const auto doc = QJsonDocument::fromJson(out);
        const auto obj = doc.object();
        m_lastCheckedAt = obj.value(QStringLiteral("checked_at")).toString();

        m_availableUpdates.clear();
        const auto arr = obj.value(QStringLiteral("updates")).toArray();
        bool anyActionable = false;
        for (const auto& item : arr) {
            const auto u = item.toObject();
            const bool act = u.value(QStringLiteral("actionable_sm89")).toBool(false);
            if (act) anyActionable = true;
            m_availableUpdates.append(u.toVariantMap());
        }

        m_hasUpdates = anyActionable || !m_availableUpdates.isEmpty();
        if (m_availableUpdates.isEmpty()) {
            m_updateSummary = QStringLiteral("Tudo atualizado (engine %1)").arg(m_basaltCommit);
            appendLog(m_updateSummary + QLatin1Char('\n'));
        } else {
            m_updateSummary = QStringLiteral("%1 atualização(ões) detectada(s).").arg(m_availableUpdates.size());
            appendLog(m_updateSummary + QLatin1Char('\n'));
        }

        const auto errs = obj.value(QStringLiteral("errors")).toArray();
        for (const auto& e : errs) {
            appendLog(QStringLiteral("[Aviso] %1\n").arg(e.toString()));
        }

        emit stateChanged();
        emit updatesChanged();
    });

    m_proc->start(py, {watcher, QStringLiteral("--once"), QStringLiteral("--json")});
}

void UpdateManager::applyBasaltUpdate()
{
    if (m_busy) return;
    const QString script = m_settings->scriptsDir() + QStringLiteral("/ia-update");
    if (!QFileInfo::exists(script)) {
        appendLog(QStringLiteral("[Erro] Script ia-update não encontrado.\n"));
        return;
    }

    m_busy = true;
    emit busyChanged();
    appendLog(QStringLiteral("[DFDX047] Executando ia-update --restart (backup + build sm_89 + smoke test)...\n"));

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_proc) appendLog(QString::fromUtf8(m_proc->readAllStandardOutput()));
    });
    connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        m_proc->deleteLater();
        m_proc = nullptr;
        m_busy = false;
        emit busyChanged();
        appendLog(QStringLiteral("\n[DFDX047] ia-update finalizado com código %1.\n").arg(code));
        if (code == 0) {
            m_hasUpdates = false;
            m_availableUpdates.clear();
            emit updatesChanged();
        }
        refreshLocalInfo();
    });

    m_proc->start(script, {QStringLiteral("--restart")});
}

void UpdateManager::rebuildAndReinstallApp()
{
    if (m_busy) return;
    const QString script = m_settings->repoDir() + QStringLiteral("/scripts/install-local.sh");
    if (!QFileInfo::exists(script)) {
        appendLog(QStringLiteral("[Erro] Script install-local.sh não encontrado em %1\n").arg(script));
        return;
    }

    m_busy = true;
    emit busyChanged();
    appendLog(QStringLiteral("[DFDX047] Recompilando e empacotando via ./scripts/install-local.sh...\n"));

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    m_proc->setWorkingDirectory(m_settings->repoDir());
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_proc) appendLog(QString::fromUtf8(m_proc->readAllStandardOutput()));
    });
    connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        m_proc->deleteLater();
        m_proc = nullptr;
        m_busy = false;
        emit busyChanged();
        appendLog(QStringLiteral("\n[DFDX047] Reinstalação finalizada com código %1.\n").arg(code));
        refreshLocalInfo();
    });

    m_proc->start(QStringLiteral("/bin/bash"), {script});
}

} // namespace dfdx
