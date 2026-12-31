// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/UpdateManager.h"

#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QVariantMap>

namespace dfdx {

UpdateManager::UpdateManager(AppSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    connect(m_settings, &AppSettings::settingsChanged, this, &UpdateManager::syncAutoCheckTimer);
    connect(&m_periodicTimer, &QTimer::timeout, this, [this]() { runCheckInternal(false); });

    m_startupTimer.setSingleShot(true);
    connect(&m_startupTimer, &QTimer::timeout, this, [this]() {
        if (m_settings && m_settings->autoCheckUpdates() && !m_busy) {
            m_startupCheckDone = true;
            runCheckInternal(false);
        }
    });

    refreshLocalInfo();
    syncAutoCheckTimer();
}

void UpdateManager::scheduleStartupCheck()
{
    if (m_startupCheckDone || m_startupTimer.isActive()) return;
    // Skip unsolicited network calls inside headless offscreen unit tests
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return;
    if (qEnvironmentVariableIsSet("DFDX047_DISABLE_STARTUP_UPDATE_CHECK")) return;
    m_startupTimer.start(3500);
}

void UpdateManager::syncAutoCheckTimer()
{
    if (m_settings->autoCheckUpdates()) {
        if (!m_periodicTimer.isActive()) {
            m_periodicTimer.start(6 * 3600 * 1000); // every 6 hours
        }
        scheduleStartupCheck();
    } else {
        m_periodicTimer.stop();
        m_startupTimer.stop();
    }
}

void UpdateManager::dismissNotification()
{
    if (!m_notificationVisible) return;
    m_notificationVisible = false;
    emit notificationChanged();
}

void UpdateManager::sendDesktopNotification(const QString& title, const QString& body)
{
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) return;
    const QString bin = QStandardPaths::findExecutable(QStringLiteral("notify-send"));
    if (bin.isEmpty()) return;
    if (!qEnvironmentVariableIsSet("DISPLAY")
        && !qEnvironmentVariableIsSet("WAYLAND_DISPLAY")
        && !qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS")) {
        return;
    }
    QProcess::startDetached(bin, {
        QStringLiteral("-u"), QStringLiteral("normal"),
        QStringLiteral("-a"), QStringLiteral("DFDX047"),
        QStringLiteral("-i"), QStringLiteral("software-update-available"),
        title,
        body
    });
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
        if (m_lastCheckedAt.isEmpty()) {
            m_lastCheckedAt = obj.value(QStringLiteral("updated_at")).toString();
        }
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
    runCheckInternal(true);
}

bool UpdateManager::applyCheckResultJson(const QByteArray& jsonBytes, bool manualTrigger, bool allowDesktopNotify)
{
    QJsonParseError parseErr;
    const auto doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        m_checkFailed = true;
        m_lastError = QStringLiteral("Resposta inválida da verificação de atualizações (%1).").arg(parseErr.errorString());
        m_updateSummary = m_lastError;
        appendLog(QStringLiteral("[Erro] %1\n").arg(m_lastError));
        emit updatesChanged();
        return false;
    }

    const auto obj = doc.object();
    const QString checkedAt = obj.value(QStringLiteral("checked_at")).toString();
    if (!checkedAt.isEmpty()) {
        m_lastCheckedAt = checkedAt;
    }
    const QString localSha = obj.value(QStringLiteral("local_sha")).toString();
    if (!localSha.isEmpty()) {
        m_basaltCommit = localSha.left(9);
    }

    m_availableUpdates.clear();
    const auto arr = obj.value(QStringLiteral("updates")).toArray();
    bool anyActionable = false;
    QStringList sigParts;
    QStringList bodyLines;
    for (const auto& item : arr) {
        const auto u = item.toObject();
        const bool act = u.value(QStringLiteral("actionable_sm89")).toBool(false);
        if (act) anyActionable = true;
        m_availableUpdates.append(u.toVariantMap());

        const QString name = u.value(QStringLiteral("name")).toString();
        const QString oldSha = u.value(QStringLiteral("old_sha")).toString();
        const QString newSha = u.value(QStringLiteral("new_sha")).toString();
        const QString title = u.value(QStringLiteral("title")).toString();
        sigParts.append(name + QLatin1Char(':') + newSha);
        bodyLines.append(QStringLiteral("%1: %2 → %3%4")
                             .arg(name, oldSha, newSha, title.isEmpty() ? QString() : QStringLiteral(" — %1").arg(title)));
    }

    const auto errs = obj.value(QStringLiteral("errors")).toArray();
    QStringList errList;
    for (const auto& e : errs) {
        const QString es = e.toString();
        errList.append(es);
        appendLog(QStringLiteral("[Aviso] %1\n").arg(es));
    }

    m_hasUpdates = anyActionable || !m_availableUpdates.isEmpty();
    if (m_hasUpdates) {
        m_checkFailed = false;
        m_lastError.clear();
        m_updateSummary = QStringLiteral("%1 atualização(ões) disponível(is) (engine %2).").arg(m_availableUpdates.size()).arg(m_basaltCommit);
        appendLog(m_updateSummary + QLatin1Char('\n'));
        for (const QString& line : bodyLines) {
            appendLog(QStringLiteral("  • %1\n").arg(line));
        }

        const QString sig = sigParts.join(QLatin1Char('|'));
        const bool isNewAlert = (sig != m_lastNotifiedSignature) || manualTrigger;
        if (isNewAlert) {
            m_lastNotifiedSignature = sig;
            m_notificationTitle = (m_availableUpdates.size() == 1)
                ? QStringLiteral("Atualização disponível no Basalt-Ada")
                : QStringLiteral("%1 atualizações disponíveis").arg(m_availableUpdates.size());
            m_notificationBody = bodyLines.join(QLatin1Char('\n'));
            m_notificationVisible = true;
            emit notificationChanged();
            emit updatesDetected(m_notificationTitle, m_notificationBody);
            if (allowDesktopNotify) {
                sendDesktopNotification(m_notificationTitle, m_notificationBody);
            }
        }
    } else if (!errList.isEmpty()) {
        m_checkFailed = true;
        m_lastError = errList.join(QStringLiteral("; "));
        m_updateSummary = QStringLiteral("Falha ao verificar atualizações (%1 erro(s) — veja o log)").arg(errList.size());
        appendLog(QStringLiteral("[Erro] %1\n").arg(m_updateSummary));
    } else {
        m_checkFailed = false;
        m_lastError.clear();
        m_updateSummary = QStringLiteral("Tudo atualizado (engine %1)").arg(m_basaltCommit);
        appendLog(m_updateSummary + QLatin1Char('\n'));
        if (m_notificationVisible) {
            m_notificationVisible = false;
            emit notificationChanged();
        }
    }

    emit stateChanged();
    emit updatesChanged();
    return !m_checkFailed;
}

void UpdateManager::runCheckInternal(bool manualTrigger)
{
    if (m_busy) return;
    const QString py = m_settings->venvPythonPath();
    const QString watcher = m_settings->scriptsDir() + QStringLiteral("/basalt_watch_updates.py");
    if (!QFileInfo::exists(py) || !QFileInfo::exists(watcher)) {
        m_checkFailed = true;
        m_lastError = QStringLiteral("basalt_watch_updates.py ou .venv não encontrados.");
        m_updateSummary = m_lastError;
        appendLog(QStringLiteral("[DFDX047] %1\n").arg(m_lastError));
        emit updatesChanged();
        return;
    }

    refreshLocalInfo();
    m_busy = true;
    emit busyChanged();
    appendLog(QStringLiteral("[DFDX047] Verificando atualizações do Basalt-Ada e Hugging Face...\n"));

    auto* proc = new QProcess(this);
    m_proc = proc;
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (m_proc != proc) return;
        const QString errMsg = proc->errorString();
        m_proc = nullptr;
        proc->deleteLater();
        m_busy = false;
        m_checkFailed = true;
        m_lastError = QStringLiteral("Falha ao iniciar verificador (%1): %2").arg(static_cast<int>(err)).arg(errMsg);
        m_updateSummary = m_lastError;
        appendLog(QStringLiteral("[Erro] %1\n").arg(m_lastError));
        emit busyChanged();
        emit updatesChanged();
    });
    connect(proc, &QProcess::finished, this, [this, proc, manualTrigger](int code, QProcess::ExitStatus) {
        if (m_proc != proc) return;
        const QByteArray out = proc->readAllStandardOutput();
        const QByteArray err = proc->readAllStandardError();
        m_proc = nullptr;
        proc->deleteLater();
        m_busy = false;
        emit busyChanged();

        if (code != 0) {
            m_checkFailed = true;
            m_lastError = QStringLiteral("Verificação retornou código %1: %2").arg(code).arg(QString::fromUtf8(err).trimmed());
            m_updateSummary = QStringLiteral("Falha ao verificar atualizações (código %1)").arg(code);
            appendLog(QStringLiteral("[Erro] %1\n").arg(m_lastError));
            emit updatesChanged();
            return;
        }

        // Trim any stray prefix before the JSON object so stdout stays resilient
        QByteArray jsonPayload = out.trimmed();
        const int braceIdx = jsonPayload.indexOf('{');
        if (braceIdx > 0) {
            jsonPayload = jsonPayload.mid(braceIdx);
        }
        applyCheckResultJson(jsonPayload, manualTrigger, true);
    });

    proc->start(py, {watcher, QStringLiteral("--once"), QStringLiteral("--json")});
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

    auto* proc = new QProcess(this);
    m_proc = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        if (m_proc == proc) appendLog(QString::fromUtf8(proc->readAllStandardOutput()));
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        if (m_proc != proc) return;
        appendLog(QStringLiteral("[Erro] Falha ao iniciar ia-update: %1\n").arg(proc->errorString()));
        m_proc = nullptr;
        proc->deleteLater();
        m_busy = false;
        emit busyChanged();
    });
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        if (m_proc != proc) return;
        m_proc = nullptr;
        proc->deleteLater();
        m_busy = false;
        emit busyChanged();
        appendLog(QStringLiteral("\n[DFDX047] ia-update finalizado com código %1.\n").arg(code));
        if (code == 0) {
            m_hasUpdates = false;
            m_checkFailed = false;
            m_lastError.clear();
            m_availableUpdates.clear();
            m_lastNotifiedSignature.clear();
            dismissNotification();
            m_updateSummary = QStringLiteral("Atualização aplicada com sucesso.");
            emit updatesChanged();
        }
        refreshLocalInfo();
    });

    proc->start(script, {QStringLiteral("--restart")});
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

    auto* proc = new QProcess(this);
    m_proc = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);
    proc->setWorkingDirectory(m_settings->repoDir());
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        if (m_proc == proc) appendLog(QString::fromUtf8(proc->readAllStandardOutput()));
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError) {
        if (m_proc != proc) return;
        appendLog(QStringLiteral("[Erro] Falha ao iniciar install-local.sh: %1\n").arg(proc->errorString()));
        m_proc = nullptr;
        proc->deleteLater();
        m_busy = false;
        emit busyChanged();
    });
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        if (m_proc != proc) return;
        m_proc = nullptr;
        proc->deleteLater();
        m_busy = false;
        emit busyChanged();
        appendLog(QStringLiteral("\n[DFDX047] Reinstalação finalizada com código %1.\n").arg(code));
        refreshLocalInfo();
    });

    proc->start(QStringLiteral("/bin/bash"), {script});
}

} // namespace dfdx
