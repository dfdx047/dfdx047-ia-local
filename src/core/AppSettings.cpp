// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "core/AppSettings.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace dfdx {

AppSettings::AppSettings(const QString& defaultBaseDir,
                         const QString& defaultDataDir,
                         QObject* parent)
    : QObject(parent)
    , m_baseDir(defaultBaseDir)
    , m_dataDir(defaultDataDir)
    , m_repoDir(defaultBaseDir + QStringLiteral("/app/dfdx047"))
{
    QDir().mkpath(m_dataDir);
    QDir().mkpath(attachmentsCacheDir());
    QDir().mkpath(memoriesExportDir());
    QDir().mkpath(backupsDir());
    load();
}

bool AppSettings::peekSoftwareRender(const QString& dataDir)
{
    QFile f(dataDir + QStringLiteral("/settings.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;
    return doc.object().value(QStringLiteral("softwareRender")).toBool(false);
}

QString AppSettings::settingsFilePath() const
{
    return m_dataDir + QStringLiteral("/settings.json");
}

QString AppSettings::databasePath() const
{
    return m_dataDir + QStringLiteral("/dfdx047.db");
}

QString AppSettings::attachmentsCacheDir() const
{
    return cacheDir() + QStringLiteral("/dfdx047_attachments");
}

QString AppSettings::memoriesExportDir() const
{
    return m_dataDir + QStringLiteral("/memories_export");
}

QString AppSettings::whisperBinaryPath() const
{
    return sttDir() + QStringLiteral("/bin/whisper-cli");
}

QString AppSettings::whisperModelPath() const
{
    QString filename = QStringLiteral("ggml-small-q5_1.bin");
    if (m_sttModel == QStringLiteral("base-q5_1")) {
        filename = QStringLiteral("ggml-base-q5_1.bin");
    } else if (m_sttModel == QStringLiteral("medium-q5_0")) {
        filename = QStringLiteral("ggml-medium-q5_0.bin");
    }
    return sttDir() + QLatin1Char('/') + filename;
}

QString AppSettings::basaltBinaryPath() const
{
    return m_baseDir + QStringLiteral("/servidor/Basalt-Ada/bin/basalt");
}

QString AppSettings::basaltBenchBinaryPath() const
{
    return m_baseDir + QStringLiteral("/servidor/Basalt-Ada/bin/basalt-bench");
}

QString AppSettings::basaltRepoDir() const
{
    return m_baseDir + QStringLiteral("/servidor/Basalt-Ada");
}

QString AppSettings::venvPythonPath() const
{
    return m_baseDir + QStringLiteral("/.venv/bin/python");
}

QString AppSettings::logFilePath() const
{
    return cacheDir() + QStringLiteral("/ia-qwen4.log");
}

QString AppSettings::modelsDir() const { return m_baseDir + QStringLiteral("/modelos"); }
QString AppSettings::scriptsDir() const { return m_baseDir + QStringLiteral("/scripts"); }
QString AppSettings::configsDir() const { return m_baseDir + QStringLiteral("/configs"); }
QString AppSettings::benchmarksDir() const { return m_baseDir + QStringLiteral("/benchmarks"); }
QString AppSettings::cacheDir() const { return m_baseDir + QStringLiteral("/cache"); }
QString AppSettings::sttDir() const { return m_baseDir + QStringLiteral("/cache/stt"); }
QString AppSettings::backupsDir() const { return m_baseDir + QStringLiteral("/backups/dfdx047"); }
QString AppSettings::exportsDir() const
{
    return m_exportsDir.trimmed().isEmpty()
        ? (m_baseDir + QStringLiteral("/exports"))
        : m_exportsDir.trimmed();
}

QString AppSettings::studioImageOutDir() const
{
    return m_studioImageOutDir.trimmed().isEmpty()
        ? (exportsDir() + QStringLiteral("/imagens"))
        : m_studioImageOutDir.trimmed();
}

QString AppSettings::studioVideoOutDir() const
{
    return m_studioVideoOutDir.trimmed().isEmpty()
        ? (exportsDir() + QStringLiteral("/videos"))
        : m_studioVideoOutDir.trimmed();
}

QString AppSettings::studioMusicOutDir() const
{
    return m_studioMusicOutDir.trimmed().isEmpty()
        ? (exportsDir() + QStringLiteral("/musicas"))
        : m_studioMusicOutDir.trimmed();
}

QString AppSettings::studioSfxOutDir() const
{
    return m_studioSfxOutDir.trimmed().isEmpty()
        ? (exportsDir() + QStringLiteral("/sfx"))
        : m_studioSfxOutDir.trimmed();
}

QString AppSettings::studioVoiceOutDir() const
{
    return m_studioVoiceOutDir.trimmed().isEmpty()
        ? (exportsDir() + QStringLiteral("/voz"))
        : m_studioVoiceOutDir.trimmed();
}

void AppSettings::resetStudioOutDir(const QString& kind)
{
    if (kind == QStringLiteral("image") || kind == QStringLiteral("imagens")) setStudioImageOutDir(QString());
    else if (kind == QStringLiteral("video") || kind == QStringLiteral("videos")) setStudioVideoOutDir(QString());
    else if (kind == QStringLiteral("music") || kind == QStringLiteral("musicas")) setStudioMusicOutDir(QString());
    else if (kind == QStringLiteral("sfx")) setStudioSfxOutDir(QString());
    else if (kind == QStringLiteral("voz") || kind == QStringLiteral("voice")) setStudioVoiceOutDir(QString());
}

QString AppSettings::serverBaseUrl() const
{
    QString host = m_serverHost.trimmed();
    if (host.startsWith(QStringLiteral("http://")) || host.startsWith(QStringLiteral("https://"))) {
        while (host.endsWith(QLatin1Char('/'))) host.chop(1);
        return host;
    }
    return QStringLiteral("http://%1:%2").arg(host).arg(m_serverPort);
}

bool AppSettings::isLocalHostConnection() const
{
    if (!m_isRemote) return true;
    const QString h = m_serverHost.toLower();
    return h.contains(QStringLiteral("127.0.0.1")) || h.contains(QStringLiteral("localhost"));
}

void AppSettings::load()
{
    QFile f(settingsFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject o = doc.object();

    if (o.contains(QStringLiteral("baseDir"))) m_baseDir = o.value(QStringLiteral("baseDir")).toString(m_baseDir);
    if (o.contains(QStringLiteral("repoDir"))) m_repoDir = o.value(QStringLiteral("repoDir")).toString(m_repoDir);
    m_backupMirrorDir = o.value(QStringLiteral("backupMirrorDir")).toString();
    m_exportsDir = o.value(QStringLiteral("exportsDir")).toString();

    m_softwareRender = o.value(QStringLiteral("softwareRender")).toBool(m_softwareRender);
    const QString loadedTheme = o.value(QStringLiteral("themeMode")).toString(m_themeMode).trimmed().toLower();
    m_themeMode = (loadedTheme == QStringLiteral("solid")) ? QStringLiteral("solid") : QStringLiteral("liquid_glass");
    const QString loadedAccent = o.value(QStringLiteral("accentColor")).toString(m_accentColor).trimmed();
    if (QColor::isValidColorName(loadedAccent)) {
        m_accentColor = QColor(loadedAccent).name(QColor::HexRgb).toUpper();
    }
    m_glassOpacity = qBound(0.45, o.value(QStringLiteral("glassOpacity")).toDouble(m_glassOpacity), 0.95);
    m_kwinBlurEnabled = o.value(QStringLiteral("kwinBlurEnabled")).toBool(m_kwinBlurEnabled);
    m_isRemote = o.value(QStringLiteral("isRemote")).toBool(m_isRemote);
    m_serverHost = o.value(QStringLiteral("serverHost")).toString(m_serverHost);
    m_serverPort = o.value(QStringLiteral("serverPort")).toInt(m_serverPort);
    m_apiKey = o.value(QStringLiteral("apiKey")).toString(m_apiKey);
    m_modelAlias = o.value(QStringLiteral("modelAlias")).toString(m_modelAlias);
    m_hubUrl = o.value(QStringLiteral("hubUrl")).toString(m_hubUrl);
    m_hubToken = o.value(QStringLiteral("hubToken")).toString(m_hubToken);
    {
        const QString dce = o.value(QStringLiteral("defaultChatEngine")).toString(m_defaultChatEngine).trimmed().toLower();
        if (dce == QStringLiteral("ask") || dce == QStringLiteral("qwen4")
            || dce == QStringLiteral("glimmer") || dce == QStringLiteral("last")) {
            m_defaultChatEngine = dce;
        }
        const QString lastEng = o.value(QStringLiteral("lastActiveLlmEngine")).toString(m_lastActiveLlmEngine).trimmed().toLower();
        if (lastEng == QStringLiteral("qwen4") || lastEng == QStringLiteral("glimmer")) {
            m_lastActiveLlmEngine = lastEng;
        }
    }
    m_studioPrefsJson = o.value(QStringLiteral("studioPrefsJson")).toString(m_studioPrefsJson);
    m_studioImageOutDir = o.value(QStringLiteral("studioImageOutDir")).toString(m_studioImageOutDir);
    m_studioVideoOutDir = o.value(QStringLiteral("studioVideoOutDir")).toString(m_studioVideoOutDir);
    m_studioMusicOutDir = o.value(QStringLiteral("studioMusicOutDir")).toString(m_studioMusicOutDir);
    m_studioSfxOutDir = o.value(QStringLiteral("studioSfxOutDir")).toString(m_studioSfxOutDir);
    m_studioVoiceOutDir = o.value(QStringLiteral("studioVoiceOutDir")).toString(m_studioVoiceOutDir);
    m_voiceApiUrl = o.value(QStringLiteral("voiceApiUrl")).toString(m_voiceApiUrl);
    m_voiceDefaultLanguage = o.value(QStringLiteral("voiceDefaultLanguage")).toString(m_voiceDefaultLanguage);
    {
        const int vsr = o.value(QStringLiteral("voiceDefaultSampleRate")).toInt(m_voiceDefaultSampleRate);
        m_voiceDefaultSampleRate = (vsr >= 44100) ? 48000 : 24000;
    }

    m_temperature = o.value(QStringLiteral("temperature")).toDouble(m_temperature);
    m_topP = o.value(QStringLiteral("topP")).toDouble(m_topP);
    m_topK = o.value(QStringLiteral("topK")).toInt(m_topK);
    m_maxTokens = o.value(QStringLiteral("maxTokens")).toInt(m_maxTokens);
    m_defaultEffort = o.value(QStringLiteral("defaultEffort")).toString(m_defaultEffort);
    m_defaultContextLimit = o.value(QStringLiteral("defaultContextLimit")).toInt(m_defaultContextLimit);
    m_defaultExecutionMode = o.value(QStringLiteral("defaultExecutionMode")).toString(m_defaultExecutionMode);
    m_defaultWebSearch = o.value(QStringLiteral("defaultWebSearch")).toBool(m_defaultWebSearch);
    m_directStyleNoEmoji = o.value(QStringLiteral("directStyleNoEmoji")).toBool(m_directStyleNoEmoji);
    m_autoOpenInspector = o.value(QStringLiteral("autoOpenInspector")).toBool(m_autoOpenInspector);
    m_artifactsEnabled = o.value(QStringLiteral("artifactsEnabled")).toBool(m_artifactsEnabled);
    m_defaultMarkdownSummary = o.value(QStringLiteral("defaultMarkdownSummary")).toBool(m_defaultMarkdownSummary);
    m_agentStepLimitEnabled = o.value(QStringLiteral("agentStepLimitEnabled")).toBool(m_agentStepLimitEnabled);
    m_agentMaxSteps = qBound(0, o.value(QStringLiteral("agentMaxSteps")).toInt(m_agentMaxSteps), 500);
    m_agentShellTimeoutSec = qBound(0, o.value(QStringLiteral("agentShellTimeoutSec")).toInt(m_agentShellTimeoutSec), 3600);
    m_inlineFileMaxKb = qBound(1, o.value(QStringLiteral("inlineFileMaxKb")).toInt(m_inlineFileMaxKb), 4096);
    m_autoCompactEnabled = o.value(QStringLiteral("autoCompactEnabled")).toBool(m_autoCompactEnabled);
    m_autoCompactThresholdPercent = qBound(50, o.value(QStringLiteral("autoCompactThresholdPercent")).toInt(m_autoCompactThresholdPercent), 95);
    m_autoCompactFixedTokens = qBound(0, o.value(QStringLiteral("autoCompactFixedTokens")).toInt(m_autoCompactFixedTokens), 245760);
    m_autoCompactSaveToMemory = o.value(QStringLiteral("autoCompactSaveToMemory")).toBool(m_autoCompactSaveToMemory);
    m_autoCompactKeepRecentMessages = qBound(1, o.value(QStringLiteral("autoCompactKeepRecentMessages")).toInt(m_autoCompactKeepRecentMessages), 20);

    // Smooth v1.0.4 migration: only upgrade untouched legacy defaults (1.0 / 0.95 / 20) to (0.60 / 0.90 / 20)
    const bool alreadyMigrated = o.value(QStringLiteral("samplingMigratedV104")).toBool(false);
    m_samplingMigratedV104 = true;
    if (!alreadyMigrated
        && qAbs(m_temperature - 1.0) < 0.001
        && qAbs(m_topP - 0.95) < 0.001
        && m_topK == 20) {
        m_temperature = 0.60;
        m_topP = 0.90;
    }

    m_sttModel = o.value(QStringLiteral("sttModel")).toString(m_sttModel);
    m_sttLanguage = o.value(QStringLiteral("sttLanguage")).toString(m_sttLanguage);
    m_sttDeviceId = o.value(QStringLiteral("sttDeviceId")).toString(m_sttDeviceId);
    m_sttUnloadTimeoutSec = o.value(QStringLiteral("sttUnloadTimeoutSec")).toInt(m_sttUnloadTimeoutSec);
    m_sttAutoSend = o.value(QStringLiteral("sttAutoSend")).toBool(m_sttAutoSend);
    m_sttPushToTalk = o.value(QStringLiteral("sttPushToTalk")).toBool(m_sttPushToTalk);
    m_sttShortcut = o.value(QStringLiteral("sttShortcut")).toString(m_sttShortcut);

    m_webProvider = o.value(QStringLiteral("webProvider")).toString(m_webProvider);
    m_searxngUrl = o.value(QStringLiteral("searxngUrl")).toString(m_searxngUrl);
    m_braveApiKey = o.value(QStringLiteral("braveApiKey")).toString(m_braveApiKey);
    m_tavilyApiKey = o.value(QStringLiteral("tavilyApiKey")).toString(m_tavilyApiKey);
    m_autoCheckUpdates = o.value(QStringLiteral("autoCheckUpdates")).toBool(m_autoCheckUpdates);
}

void AppSettings::save()
{
    QDir().mkpath(m_dataDir);
    QJsonObject o;
    o.insert(QStringLiteral("baseDir"), m_baseDir);
    o.insert(QStringLiteral("repoDir"), m_repoDir);
    o.insert(QStringLiteral("backupMirrorDir"), m_backupMirrorDir);
    o.insert(QStringLiteral("exportsDir"), m_exportsDir);
    o.insert(QStringLiteral("softwareRender"), m_softwareRender);
    o.insert(QStringLiteral("themeMode"), m_themeMode);
    o.insert(QStringLiteral("accentColor"), m_accentColor);
    o.insert(QStringLiteral("glassOpacity"), m_glassOpacity);
    o.insert(QStringLiteral("kwinBlurEnabled"), m_kwinBlurEnabled);
    o.insert(QStringLiteral("isRemote"), m_isRemote);
    o.insert(QStringLiteral("serverHost"), m_serverHost);
    o.insert(QStringLiteral("serverPort"), m_serverPort);
    o.insert(QStringLiteral("apiKey"), m_apiKey);
    o.insert(QStringLiteral("modelAlias"), m_modelAlias);
    o.insert(QStringLiteral("hubUrl"), m_hubUrl);
    o.insert(QStringLiteral("hubToken"), m_hubToken);
    o.insert(QStringLiteral("defaultChatEngine"), m_defaultChatEngine);
    o.insert(QStringLiteral("lastActiveLlmEngine"), m_lastActiveLlmEngine);
    o.insert(QStringLiteral("studioPrefsJson"), m_studioPrefsJson);
    o.insert(QStringLiteral("studioImageOutDir"), m_studioImageOutDir);
    o.insert(QStringLiteral("studioVideoOutDir"), m_studioVideoOutDir);
    o.insert(QStringLiteral("studioMusicOutDir"), m_studioMusicOutDir);
    o.insert(QStringLiteral("studioSfxOutDir"), m_studioSfxOutDir);
    o.insert(QStringLiteral("studioVoiceOutDir"), m_studioVoiceOutDir);
    o.insert(QStringLiteral("voiceApiUrl"), m_voiceApiUrl);
    o.insert(QStringLiteral("voiceDefaultLanguage"), m_voiceDefaultLanguage);
    o.insert(QStringLiteral("voiceDefaultSampleRate"), m_voiceDefaultSampleRate);
    o.insert(QStringLiteral("temperature"), m_temperature);
    o.insert(QStringLiteral("topP"), m_topP);
    o.insert(QStringLiteral("topK"), m_topK);
    o.insert(QStringLiteral("maxTokens"), m_maxTokens);
    o.insert(QStringLiteral("defaultEffort"), m_defaultEffort);
    o.insert(QStringLiteral("defaultContextLimit"), m_defaultContextLimit);
    o.insert(QStringLiteral("defaultExecutionMode"), m_defaultExecutionMode);
    o.insert(QStringLiteral("defaultWebSearch"), m_defaultWebSearch);
    o.insert(QStringLiteral("directStyleNoEmoji"), m_directStyleNoEmoji);
    o.insert(QStringLiteral("autoOpenInspector"), m_autoOpenInspector);
    o.insert(QStringLiteral("artifactsEnabled"), m_artifactsEnabled);
    o.insert(QStringLiteral("defaultMarkdownSummary"), m_defaultMarkdownSummary);
    o.insert(QStringLiteral("agentStepLimitEnabled"), m_agentStepLimitEnabled);
    o.insert(QStringLiteral("agentMaxSteps"), m_agentMaxSteps);
    o.insert(QStringLiteral("agentShellTimeoutSec"), m_agentShellTimeoutSec);
    o.insert(QStringLiteral("inlineFileMaxKb"), m_inlineFileMaxKb);
    o.insert(QStringLiteral("autoCompactEnabled"), m_autoCompactEnabled);
    o.insert(QStringLiteral("autoCompactThresholdPercent"), m_autoCompactThresholdPercent);
    o.insert(QStringLiteral("autoCompactFixedTokens"), m_autoCompactFixedTokens);
    o.insert(QStringLiteral("autoCompactSaveToMemory"), m_autoCompactSaveToMemory);
    o.insert(QStringLiteral("autoCompactKeepRecentMessages"), m_autoCompactKeepRecentMessages);
    o.insert(QStringLiteral("samplingMigratedV104"), m_samplingMigratedV104);
    o.insert(QStringLiteral("sttModel"), m_sttModel);
    o.insert(QStringLiteral("sttLanguage"), m_sttLanguage);
    o.insert(QStringLiteral("sttDeviceId"), m_sttDeviceId);
    o.insert(QStringLiteral("sttUnloadTimeoutSec"), m_sttUnloadTimeoutSec);
    o.insert(QStringLiteral("sttAutoSend"), m_sttAutoSend);
    o.insert(QStringLiteral("sttPushToTalk"), m_sttPushToTalk);
    o.insert(QStringLiteral("sttShortcut"), m_sttShortcut);
    o.insert(QStringLiteral("webProvider"), m_webProvider);
    o.insert(QStringLiteral("searxngUrl"), m_searxngUrl);
    o.insert(QStringLiteral("braveApiKey"), m_braveApiKey);
    o.insert(QStringLiteral("tavilyApiKey"), m_tavilyApiKey);
    o.insert(QStringLiteral("autoCheckUpdates"), m_autoCheckUpdates);

    QSaveFile file(settingsFilePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
        file.commit();
    }
}

#define SET_AND_SAVE(member, value) \
    if (member == (value)) return; \
    member = (value); \
    save(); \
    emit settingsChanged();

void AppSettings::setBaseDir(const QString& v) { SET_AND_SAVE(m_baseDir, v) }
void AppSettings::setDataDir(const QString& v) { SET_AND_SAVE(m_dataDir, v) }
void AppSettings::setRepoDir(const QString& v) { SET_AND_SAVE(m_repoDir, v) }
void AppSettings::setBackupMirrorDir(const QString& v) { SET_AND_SAVE(m_backupMirrorDir, v) }
void AppSettings::setExportsDir(const QString& v) { SET_AND_SAVE(m_exportsDir, v.trimmed()) }
void AppSettings::setSoftwareRender(bool v) { SET_AND_SAVE(m_softwareRender, v) }

void AppSettings::setSoftwareRenderActive(bool v)
{
    if (m_softwareRenderActive == v) return;
    m_softwareRenderActive = v;
    emit runtimeInfoChanged();
}

void AppSettings::setKwinBlurSupported(bool v)
{
    if (m_kwinBlurSupported == v) return;
    m_kwinBlurSupported = v;
    emit runtimeInfoChanged();
}

void AppSettings::setThemeMode(const QString& v)
{
    const QString norm = (v.trimmed().toLower() == QStringLiteral("solid"))
        ? QStringLiteral("solid")
        : QStringLiteral("liquid_glass");
    SET_AND_SAVE(m_themeMode, norm)
}

void AppSettings::setAccentColor(const QString& v)
{
    QString raw = v.trimmed();
    if (!raw.startsWith(QLatin1Char('#')) && raw.size() == 6) {
        raw.prepend(QLatin1Char('#'));
    }
    if (!QColor::isValidColorName(raw)) return;
    const QString norm = QColor(raw).name(QColor::HexRgb).toUpper();
    SET_AND_SAVE(m_accentColor, norm)
}

void AppSettings::setGlassOpacity(double v)
{
    const double clamped = qBound(0.45, v, 0.95);
    if (qAbs(m_glassOpacity - clamped) < 0.001) return;
    m_glassOpacity = clamped;
    save();
    emit settingsChanged();
}

void AppSettings::setKwinBlurEnabled(bool v) { SET_AND_SAVE(m_kwinBlurEnabled, v) }

void AppSettings::resetThemeDefaults()
{
    m_themeMode = QStringLiteral("liquid_glass");
    m_accentColor = QStringLiteral("#D97757");
    m_glassOpacity = 0.78;
    m_kwinBlurEnabled = true;
    save();
    emit settingsChanged();
}

void AppSettings::resetSamplingDefaults()
{
    resetSamplingDefaultsForEngine(QString(), QString());
}

void AppSettings::resetSamplingDefaultsForEngine(const QString& engine, const QString& effort)
{
    const QString eng = engine.trimmed().toLower();
    const QString eff = effort.trimmed().toLower();
    if (eng == QStringLiteral("glimmer")) {
        m_temperature = 1.0;
        m_topP = 0.95;
        m_topK = 64;
        m_maxTokens = 0;
    } else if (eng == QStringLiteral("qwen4")) {
        if (eff == QStringLiteral("off") || eff == QStringLiteral("none")) {
            m_temperature = 0.70;
            m_topP = 0.80;
            m_topK = 20;
            m_maxTokens = 0;
        } else {
            m_temperature = 1.0;
            m_topP = 0.95;
            m_topK = 20;
            m_maxTokens = 0;
        }
    } else {
        m_temperature = 0.60;
        m_topP = 0.90;
        m_topK = 20;
        m_maxTokens = 0;
    }
    m_samplingMigratedV104 = true;
    save();
    emit settingsChanged();
}
void AppSettings::setIsRemote(bool v) { SET_AND_SAVE(m_isRemote, v) }
void AppSettings::setServerHost(const QString& v) { SET_AND_SAVE(m_serverHost, v) }
void AppSettings::setServerPort(int v) { SET_AND_SAVE(m_serverPort, v) }
void AppSettings::setApiKey(const QString& v) { SET_AND_SAVE(m_apiKey, v) }
void AppSettings::setModelAlias(const QString& v) { SET_AND_SAVE(m_modelAlias, v) }
void AppSettings::setHubUrl(const QString& v) { SET_AND_SAVE(m_hubUrl, v.trimmed()) }
void AppSettings::setHubToken(const QString& v) { SET_AND_SAVE(m_hubToken, v.trimmed()) }
void AppSettings::setDefaultChatEngine(const QString& v)
{
    QString norm = v.trimmed().toLower();
    if (norm != QStringLiteral("qwen4") && norm != QStringLiteral("glimmer") && norm != QStringLiteral("last")) {
        norm = QStringLiteral("ask");
    }
    SET_AND_SAVE(m_defaultChatEngine, norm)
}
void AppSettings::setLastActiveLlmEngine(const QString& v)
{
    const QString norm = v.trimmed().toLower();
    if (norm != QStringLiteral("qwen4") && norm != QStringLiteral("glimmer")) return;
    SET_AND_SAVE(m_lastActiveLlmEngine, norm)
}
void AppSettings::setStudioPrefsJson(const QString& v) { SET_AND_SAVE(m_studioPrefsJson, v) }
void AppSettings::setStudioImageOutDir(const QString& v) { SET_AND_SAVE(m_studioImageOutDir, v.trimmed()) }
void AppSettings::setStudioVideoOutDir(const QString& v) { SET_AND_SAVE(m_studioVideoOutDir, v.trimmed()) }
void AppSettings::setStudioMusicOutDir(const QString& v) { SET_AND_SAVE(m_studioMusicOutDir, v.trimmed()) }
void AppSettings::setStudioSfxOutDir(const QString& v) { SET_AND_SAVE(m_studioSfxOutDir, v.trimmed()) }
void AppSettings::setStudioVoiceOutDir(const QString& v) { SET_AND_SAVE(m_studioVoiceOutDir, v.trimmed()) }
void AppSettings::setVoiceApiUrl(const QString& v) { SET_AND_SAVE(m_voiceApiUrl, v.trimmed()) }
void AppSettings::setVoiceDefaultLanguage(const QString& v)
{
    const QString norm = v.trimmed().isEmpty() ? QStringLiteral("Portuguese") : v.trimmed();
    SET_AND_SAVE(m_voiceDefaultLanguage, norm)
}
void AppSettings::setVoiceDefaultSampleRate(int v)
{
    const int norm = (v >= 44100) ? 48000 : 24000;
    SET_AND_SAVE(m_voiceDefaultSampleRate, norm)
}
void AppSettings::setTemperature(double v)
{
    const double clamped = qBound(0.0, v, 2.0);
    if (qAbs(m_temperature - clamped) < 0.0005) return;
    m_temperature = clamped;
    save();
    emit settingsChanged();
}

void AppSettings::setTopP(double v)
{
    const double clamped = qBound(0.1, v, 1.0);
    if (qAbs(m_topP - clamped) < 0.0005) return;
    m_topP = clamped;
    save();
    emit settingsChanged();
}

void AppSettings::setTopK(int v) { SET_AND_SAVE(m_topK, qBound(0, v, 200)) }
void AppSettings::setMaxTokens(int v) { SET_AND_SAVE(m_maxTokens, qBound(0, v, 262144)) }
void AppSettings::setDefaultEffort(const QString& v) { SET_AND_SAVE(m_defaultEffort, v) }
void AppSettings::setDefaultContextLimit(int v) { SET_AND_SAVE(m_defaultContextLimit, v) }
void AppSettings::setDefaultExecutionMode(const QString& v) { SET_AND_SAVE(m_defaultExecutionMode, v) }
void AppSettings::setDefaultWebSearch(bool v) { SET_AND_SAVE(m_defaultWebSearch, v) }
void AppSettings::setDirectStyleNoEmoji(bool v) { SET_AND_SAVE(m_directStyleNoEmoji, v) }
void AppSettings::setAutoOpenInspector(bool v) { SET_AND_SAVE(m_autoOpenInspector, v) }
void AppSettings::setArtifactsEnabled(bool v) { SET_AND_SAVE(m_artifactsEnabled, v) }
void AppSettings::setDefaultMarkdownSummary(bool v) { SET_AND_SAVE(m_defaultMarkdownSummary, v) }
void AppSettings::setAgentStepLimitEnabled(bool v) { SET_AND_SAVE(m_agentStepLimitEnabled, v) }
void AppSettings::setAgentMaxSteps(int v) { SET_AND_SAVE(m_agentMaxSteps, qBound(0, v, 500)) }
void AppSettings::setAgentShellTimeoutSec(int v) { SET_AND_SAVE(m_agentShellTimeoutSec, qBound(0, v, 3600)) }
void AppSettings::setInlineFileMaxKb(int v) { SET_AND_SAVE(m_inlineFileMaxKb, qBound(1, v, 4096)) }
void AppSettings::setAutoCompactEnabled(bool v) { SET_AND_SAVE(m_autoCompactEnabled, v) }
void AppSettings::setAutoCompactThresholdPercent(int v) { SET_AND_SAVE(m_autoCompactThresholdPercent, qBound(50, v, 95)) }
void AppSettings::setAutoCompactFixedTokens(int v) { SET_AND_SAVE(m_autoCompactFixedTokens, qBound(0, v, 245760)) }
void AppSettings::setAutoCompactSaveToMemory(bool v) { SET_AND_SAVE(m_autoCompactSaveToMemory, v) }
void AppSettings::setAutoCompactKeepRecentMessages(int v) { SET_AND_SAVE(m_autoCompactKeepRecentMessages, qBound(1, v, 20)) }
void AppSettings::setSttModel(const QString& v) { SET_AND_SAVE(m_sttModel, v) }
void AppSettings::setSttLanguage(const QString& v) { SET_AND_SAVE(m_sttLanguage, v) }
void AppSettings::setSttDeviceId(const QString& v) { SET_AND_SAVE(m_sttDeviceId, v) }
void AppSettings::setSttUnloadTimeoutSec(int v) { SET_AND_SAVE(m_sttUnloadTimeoutSec, v) }
void AppSettings::setSttAutoSend(bool v) { SET_AND_SAVE(m_sttAutoSend, v) }
void AppSettings::setSttPushToTalk(bool v) { SET_AND_SAVE(m_sttPushToTalk, v) }
void AppSettings::setSttShortcut(const QString& v) { SET_AND_SAVE(m_sttShortcut, v) }
void AppSettings::setWebProvider(const QString& v) { SET_AND_SAVE(m_webProvider, v) }
void AppSettings::setSearxngUrl(const QString& v) { SET_AND_SAVE(m_searxngUrl, v) }
void AppSettings::setBraveApiKey(const QString& v) { SET_AND_SAVE(m_braveApiKey, v) }
void AppSettings::setTavilyApiKey(const QString& v) { SET_AND_SAVE(m_tavilyApiKey, v) }
void AppSettings::setAutoCheckUpdates(bool v) { SET_AND_SAVE(m_autoCheckUpdates, v) }

#undef SET_AND_SAVE

} // namespace dfdx
