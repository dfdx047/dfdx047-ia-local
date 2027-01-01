// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/ServerManager.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>

namespace dfdx {

ServerManager::ServerManager(AppSettings* settings,
                             Database* db,
                             PlatformBridge* platform,
                             LlmClient* client,
                             QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
    , m_platform(platform)
    , m_client(client)
{
    connect(m_client, &LlmClient::healthReceived, this, [this](bool ok, const QJsonObject& body) {
        m_serverOnline = ok;
        if (ok) {
            m_serverLoaded = body.value(QStringLiteral("loaded")).toBool(false);
            m_serverLoading = body.value(QStringLiteral("loading")).toBool(false);
            m_loadPercent = body.value(QStringLiteral("percent")).toInt(m_serverLoaded ? 100 : 0);
            m_activeModelName = body.value(QStringLiteral("model")).toString();
            const int ctx = body.value(QStringLiteral("max_context")).toInt(0);
            if (ctx > 0) m_serverMaxContext = ctx;
            m_serverImagesEnabled = body.value(QStringLiteral("images")).toBool(true);
        } else {
            m_serverLoaded = false;
            m_serverLoading = false;
            m_loadPercent = 0;
            m_serverBusy = false;
            m_detectedArchitecture.clear();
        }
        emit telemetryChanged();
    });

    connect(m_client, &LlmClient::modelsInfoReceived, this,
            [this](bool ok, const QStringList& models, int contextLength, const QString& architecture, const QString&) {
        if (!ok) return;
        bool changed = false;
        if (contextLength > 0 && m_serverMaxContext != contextLength) {
            m_serverMaxContext = contextLength;
            changed = true;
        }
        if (!architecture.isEmpty() && m_detectedArchitecture != architecture) {
            m_detectedArchitecture = architecture;
            changed = true;
        }
        if (m_activeModelName.isEmpty() && !models.isEmpty()) {
            m_activeModelName = models.first();
            changed = true;
        }
        if (changed) {
            emit telemetryChanged();
        }
    });

    connect(m_client, &LlmClient::statusReceived, this, [this](bool ok, const QJsonObject& body) {
        if (!ok) return;
        m_serverBusy = body.value(QStringLiteral("busy")).toBool(false);
        const double rate = body.value(QStringLiteral("rate")).toDouble(0.0);
        if (rate > 0.0) {
            m_currentTokPerSec = rate;
        } else if (!m_serverBusy) {
            m_currentTokPerSec = 0.0;
        }
        emit telemetryChanged();
    });

    connect(m_client, &LlmClient::trimCompleted, this, [this](bool ok, const QString& msg) {
        m_lastTrimOk = ok;
        m_lastTrimStatus = msg;
        emit trimStatusChanged();
        setStatusBanner(msg);
    });

    m_pollTimer.setInterval(2000);
    connect(&m_pollTimer, &QTimer::timeout, this, &ServerManager::onPollTick);
    m_pollTimer.start();
    onPollTick();
}

void ServerManager::setWindowActive(bool active)
{
    if (m_windowActive == active) return;
    m_windowActive = active;
    if (m_windowActive) {
        m_pollTimer.start();
        onPollTick();
    } else {
        m_pollTimer.stop();
    }
}

void ServerManager::refreshNow()
{
    onPollTick();
}

void ServerManager::onPollTick()
{
    const auto mem = m_platform->systemMemoryInfo();
    m_ramUsedMiB = mem.usedMiB;
    m_ramTotalMiB = mem.totalMiB;
    m_appRssMiB = m_platform->processRssMiB();

    const auto gpu = m_platform->gpuVramInfo();
    if (gpu.available) {
        m_gpuName = gpu.name;
        m_vramUsedMiB = gpu.usedMiB;
        m_vramTotalMiB = gpu.totalMiB;
    }

    m_client->checkHealth();
    if (m_serverOnline && m_serverLoaded) {
        m_client->fetchStatus();
        m_client->fetchModels();
    }
    tailLogFile();
    emit telemetryChanged();
}

QString ServerManager::detectedLlmEngine() const
{
    const QString arch = m_detectedArchitecture.toLower();
    const QString name = m_activeModelName.toLower();
    if (arch.contains(QStringLiteral("glimmer")) || name.contains(QStringLiteral("glimmer"))) {
        return QStringLiteral("glimmer");
    }
    if (arch.contains(QStringLiteral("qwen")) || name.contains(QStringLiteral("qwen"))) {
        return QStringLiteral("qwen4");
    }
    return QString();
}

QString ServerManager::resolveActiveLogPath() const
{
    const QString qwenLog = m_settings->logFilePath();
    const QString glimmerLog = m_settings->cacheDir() + QStringLiteral("/ia-glimmer.log");

    const QString det = detectedLlmEngine();
    if (det == QStringLiteral("glimmer") && QFileInfo::exists(glimmerLog)) {
        return glimmerLog;
    }
    if (det == QStringLiteral("qwen4") && QFileInfo::exists(qwenLog)) {
        return qwenLog;
    }

    const QFileInfo qfi(qwenLog);
    const QFileInfo gfi(glimmerLog);
    if (gfi.exists() && (!qfi.exists() || gfi.lastModified() > qfi.lastModified())) {
        return glimmerLog;
    }
    return qwenLog;
}

void ServerManager::tailLogFile()
{
    const QString path = resolveActiveLogPath();
    if (path != m_currentLogPath) {
        m_currentLogPath = path;
        m_logOffset = 0;
        m_logLines.clear();
        emit logChanged();
    }
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    const qint64 sz = f.size();
    if (sz < m_logOffset) {
        // Log file truncated or rotated
        m_logOffset = 0;
        m_logLines.clear();
    }
    if (m_logOffset == 0 && sz > 65536) {
        m_logOffset = sz - 65536;
    }
    if (sz == m_logOffset) {
        return;
    }
    f.seek(m_logOffset);
    const QByteArray chunk = f.readAll();
    m_logOffset = f.pos();

    const QString text = QString::fromUtf8(chunk);
    const QStringList newLines = text.split(QLatin1Char('\n'));
    for (const QString& line : newLines) {
        if (!line.isEmpty()) {
            m_logLines.append(line);
        }
    }
    while (m_logLines.size() > MaxLogLines) {
        m_logLines.removeFirst();
    }
    emit logChanged();
}

QString ServerManager::logText() const
{
    return m_logLines.join(QLatin1Char('\n'));
}

void ServerManager::clearLogView()
{
    m_logLines.clear();
    emit logChanged();
}

void ServerManager::setStatusBanner(const QString& msg)
{
    m_statusBanner = msg;
    emit statusBannerChanged();
}

void ServerManager::startServer()
{
    if (m_settings->isRemote()) {
        setStatusBanner(QStringLiteral("Perfil remoto ativo: verifique conexão com %1").arg(m_settings->serverBaseUrl()));
        refreshNow();
        return;
    }
    if (m_operationInProgress) return;
    m_operationInProgress = true;
    emit operationChanged();
    setStatusBanner(QStringLiteral("Encerrando instâncias antigas e iniciando Basalt-Ada..."));

    auto* stopProc = new QProcess(this);
    const QString stopScript = m_settings->scriptsDir() + QStringLiteral("/ia-stop");
    connect(stopProc, &QProcess::finished, this, [this, stopProc](int, QProcess::ExitStatus) {
        stopProc->deleteLater();
        launchActiveLocalProfile();
    });
    if (QFileInfo::exists(stopScript)) {
        stopProc->start(stopScript, {});
    } else {
        stopProc->deleteLater();
        launchActiveLocalProfile();
    }
}

void ServerManager::launchActiveLocalProfile()
{
    const auto activeOpt = m_db->getActiveServerProfile();
    const bool isGlimmerProfile = activeOpt.has_value()
        && activeOpt->modelPath.contains(QStringLiteral("glimmer"), Qt::CaseInsensitive);
    const QString logPath = isGlimmerProfile
        ? (m_settings->cacheDir() + QStringLiteral("/ia-glimmer.log"))
        : m_settings->logFilePath();
    QDir().mkpath(QFileInfo(logPath).absolutePath());
    {
        QFile f(logPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write("[DFDX047] Iniciando servidor Basalt-Ada...\n");
        }
    }
    m_currentLogPath = logPath;
    m_logOffset = 0;
    m_logLines.clear();
    emit logChanged();

    bool started = false;
    if (activeOpt.has_value() && !activeOpt->modelPath.isEmpty() && QFileInfo::exists(m_settings->basaltBinaryPath())) {
        const auto& p = *activeOpt;
        QStringList args;
        args << QStringLiteral("serve") << p.modelPath
             << QStringLiteral("--python") << m_settings->venvPythonPath()
             << QStringLiteral("--alias") << (p.modelAlias.isEmpty() ? QStringLiteral("local") : p.modelAlias)
             << QStringLiteral("--host") << (p.host.isEmpty() ? QStringLiteral("127.0.0.1") : p.host)
             << QStringLiteral("--port") << QString::number(p.port > 0 ? p.port : 8080)
             << QStringLiteral("--max-context") << QString::number(p.maxContext > 0 ? p.maxContext : 262144)
             << QStringLiteral("--kv") << (p.kvCache.isEmpty() ? QStringLiteral("int8") : p.kvCache)
             << QStringLiteral("--vision") << (p.visionMode.isEmpty() ? QStringLiteral("dynamic") : p.visionMode)
             << QStringLiteral("--reasoning-effort") << (p.defaultEffort.isEmpty() ? QStringLiteral("high") : p.defaultEffort);

        if (isGlimmerProfile) {
            args << QStringLiteral("--kv-resident") << QStringLiteral("auto")
                 << QStringLiteral("--vram-reserve-mib") << QString::number(p.vramReserveMiB > 0 ? p.vramReserveMiB : 640)
                 << QStringLiteral("--spec") << QString::number(p.specTokens > 0 ? p.specTokens : 16);
        } else {
            args << QStringLiteral("--ple-io") << (p.pleIo.isEmpty() ? QStringLiteral("direct") : p.pleIo)
                 << QStringLiteral("--ram-reserve-mib") << QString::number(p.ramReserveMiB);
            if (p.vramReserveMiB > 0) {
                args << QStringLiteral("--vram-reserve-mib") << QString::number(p.vramReserveMiB);
            }
            if (p.residentExperts) {
                args << QStringLiteral("--resident-experts");
            }
            if (!p.drafter.isEmpty() && p.drafter != QStringLiteral("none")) {
                args << QStringLiteral("--drafter") << p.drafter
                     << QStringLiteral("--spec") << QString::number(p.specTokens > 0 ? p.specTokens : 8);
            }
            if (!p.profPath.isEmpty()) {
                args << QStringLiteral("--expert-profile-save") << p.profPath;
            }
        }
        if (!p.extraArgs.trimmed().isEmpty()) {
            args.append(QProcess::splitCommand(p.extraArgs));
        }

        // Launch detached via bash redirecting to ia-qwen4.log
        QString escapedCmd = QStringLiteral("\"%1\"").arg(m_settings->basaltBinaryPath());
        for (const QString& a : args) {
            QString esc = a;
            esc.replace(QLatin1Char('"'), QStringLiteral("\\\""));
            escapedCmd += QStringLiteral(" \"%1\"").arg(esc);
        }
        const QString shellLine = QStringLiteral("%1 >> \"%2\" 2>&1").arg(escapedCmd, logPath);
        started = QProcess::startDetached(QStringLiteral("/bin/bash"), {QStringLiteral("-lc"), shellLine}, m_settings->basaltRepoDir());
    } else {
        const QString iaQwen = m_settings->scriptsDir() + QStringLiteral("/ia-qwen4");
        const QString shellLine = QStringLiteral("\"%1\" %2 --no-watch >> \"%3\" 2>&1")
                                      .arg(iaQwen, QString::number(m_settings->serverPort()), logPath);
        started = QProcess::startDetached(QStringLiteral("/bin/bash"), {QStringLiteral("-lc"), shellLine});
    }

    m_operationInProgress = false;
    emit operationChanged();
    setStatusBanner(started
        ? QStringLiteral("Basalt-Ada iniciado em segundo plano. Aguardando carregamento dos pesos...")
        : QStringLiteral("Falha ao iniciar Basalt-Ada. Verifique os caminhos nas Configurações."));
    refreshNow();
}

void ServerManager::stopServer()
{
    if (m_settings->isRemote()) {
        setStatusBanner(QStringLiteral("Não é possível parar um servidor remoto por este botão."));
        return;
    }
    if (m_operationInProgress) return;
    m_operationInProgress = true;
    emit operationChanged();
    setStatusBanner(QStringLiteral("Parando Basalt-Ada via ia-stop..."));

    auto* proc = new QProcess(this);
    const QString stopScript = m_settings->scriptsDir() + QStringLiteral("/ia-stop");
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus) {
        proc->deleteLater();
        m_operationInProgress = false;
        emit operationChanged();
        setStatusBanner(code == 0
            ? QStringLiteral("Servidor encerrado e VRAM liberada.")
            : QStringLiteral("ia-stop finalizado com código %1.").arg(code));
        refreshNow();
    });
    proc->start(stopScript, {});
}

void ServerManager::restartServer()
{
    startServer();
}

void ServerManager::trimVram()
{
    m_client->trimVram();
}

} // namespace dfdx
