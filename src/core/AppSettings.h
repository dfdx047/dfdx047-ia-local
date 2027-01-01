// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QObject>
#include <QString>

namespace dfdx {

/**
 * @brief Centralized persistent settings and path configuration for DFDX047.
 * Never scatter hardcoded paths across modules; every directory is resolved here.
 */
class AppSettings : public QObject {
    Q_OBJECT

    // Paths
    Q_PROPERTY(QString baseDir READ baseDir WRITE setBaseDir NOTIFY settingsChanged)
    Q_PROPERTY(QString dataDir READ dataDir WRITE setDataDir NOTIFY settingsChanged)
    Q_PROPERTY(QString modelsDir READ modelsDir NOTIFY settingsChanged)
    Q_PROPERTY(QString scriptsDir READ scriptsDir NOTIFY settingsChanged)
    Q_PROPERTY(QString configsDir READ configsDir NOTIFY settingsChanged)
    Q_PROPERTY(QString benchmarksDir READ benchmarksDir NOTIFY settingsChanged)
    Q_PROPERTY(QString cacheDir READ cacheDir NOTIFY settingsChanged)
    Q_PROPERTY(QString sttDir READ sttDir NOTIFY settingsChanged)
    Q_PROPERTY(QString backupsDir READ backupsDir NOTIFY settingsChanged)
    Q_PROPERTY(QString exportsDir READ exportsDir WRITE setExportsDir NOTIFY settingsChanged)
    Q_PROPERTY(QString logFilePath READ logFilePath NOTIFY settingsChanged)
    Q_PROPERTY(QString repoDir READ repoDir WRITE setRepoDir NOTIFY settingsChanged)
    Q_PROPERTY(QString backupMirrorDir READ backupMirrorDir WRITE setBackupMirrorDir NOTIFY settingsChanged)

    // Rendering & UI / Themes
    Q_PROPERTY(bool softwareRender READ softwareRender WRITE setSoftwareRender NOTIFY settingsChanged)
    Q_PROPERTY(bool softwareRenderActive READ softwareRenderActive NOTIFY runtimeInfoChanged)
    Q_PROPERTY(bool kwinBlurSupported READ kwinBlurSupported NOTIFY runtimeInfoChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY settingsChanged)
    Q_PROPERTY(QString accentColor READ accentColor WRITE setAccentColor NOTIFY settingsChanged)
    Q_PROPERTY(double glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY settingsChanged)
    Q_PROPERTY(bool kwinBlurEnabled READ kwinBlurEnabled WRITE setKwinBlurEnabled NOTIFY settingsChanged)

    // Connection / Active Server
    Q_PROPERTY(bool isRemote READ isRemote WRITE setIsRemote NOTIFY settingsChanged)
    Q_PROPERTY(QString serverHost READ serverHost WRITE setServerHost NOTIFY settingsChanged)
    Q_PROPERTY(int serverPort READ serverPort WRITE setServerPort NOTIFY settingsChanged)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY settingsChanged)
    Q_PROPERTY(QString modelAlias READ modelAlias WRITE setModelAlias NOTIFY settingsChanged)
    Q_PROPERTY(QString serverBaseUrl READ serverBaseUrl NOTIFY settingsChanged)

    // Multimodal Hub (PC local or remote Mac mini M4) & Studio preferences
    Q_PROPERTY(QString hubUrl READ hubUrl WRITE setHubUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString hubToken READ hubToken WRITE setHubToken NOTIFY settingsChanged)
    Q_PROPERTY(QString defaultChatEngine READ defaultChatEngine WRITE setDefaultChatEngine NOTIFY settingsChanged)
    Q_PROPERTY(QString lastActiveLlmEngine READ lastActiveLlmEngine WRITE setLastActiveLlmEngine NOTIFY settingsChanged)
    Q_PROPERTY(QString studioPrefsJson READ studioPrefsJson WRITE setStudioPrefsJson NOTIFY settingsChanged)
    Q_PROPERTY(QString studioImageOutDir READ studioImageOutDir WRITE setStudioImageOutDir NOTIFY settingsChanged)
    Q_PROPERTY(QString studioVideoOutDir READ studioVideoOutDir WRITE setStudioVideoOutDir NOTIFY settingsChanged)
    Q_PROPERTY(QString studioMusicOutDir READ studioMusicOutDir WRITE setStudioMusicOutDir NOTIFY settingsChanged)
    Q_PROPERTY(QString studioSfxOutDir READ studioSfxOutDir WRITE setStudioSfxOutDir NOTIFY settingsChanged)
    Q_PROPERTY(QString studioVoiceOutDir READ studioVoiceOutDir WRITE setStudioVoiceOutDir NOTIFY settingsChanged)
    Q_PROPERTY(QString voiceApiUrl READ voiceApiUrl WRITE setVoiceApiUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString voiceDefaultLanguage READ voiceDefaultLanguage WRITE setVoiceDefaultLanguage NOTIFY settingsChanged)
    Q_PROPERTY(int voiceDefaultSampleRate READ voiceDefaultSampleRate WRITE setVoiceDefaultSampleRate NOTIFY settingsChanged)

    // Sampling & Chat defaults
    Q_PROPERTY(double temperature READ temperature WRITE setTemperature NOTIFY settingsChanged)
    Q_PROPERTY(double topP READ topP WRITE setTopP NOTIFY settingsChanged)
    Q_PROPERTY(int topK READ topK WRITE setTopK NOTIFY settingsChanged)
    Q_PROPERTY(int maxTokens READ maxTokens WRITE setMaxTokens NOTIFY settingsChanged)
    Q_PROPERTY(QString defaultEffort READ defaultEffort WRITE setDefaultEffort NOTIFY settingsChanged)
    Q_PROPERTY(int defaultContextLimit READ defaultContextLimit WRITE setDefaultContextLimit NOTIFY settingsChanged)
    Q_PROPERTY(QString defaultExecutionMode READ defaultExecutionMode WRITE setDefaultExecutionMode NOTIFY settingsChanged)
    Q_PROPERTY(bool defaultWebSearch READ defaultWebSearch WRITE setDefaultWebSearch NOTIFY settingsChanged)
    Q_PROPERTY(bool directStyleNoEmoji READ directStyleNoEmoji WRITE setDirectStyleNoEmoji NOTIFY settingsChanged)
    Q_PROPERTY(bool autoOpenInspector READ autoOpenInspector WRITE setAutoOpenInspector NOTIFY settingsChanged)
    Q_PROPERTY(bool artifactsEnabled READ artifactsEnabled WRITE setArtifactsEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool defaultMarkdownSummary READ defaultMarkdownSummary WRITE setDefaultMarkdownSummary NOTIFY settingsChanged)
    Q_PROPERTY(bool agentStepLimitEnabled READ agentStepLimitEnabled WRITE setAgentStepLimitEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int agentMaxSteps READ agentMaxSteps WRITE setAgentMaxSteps NOTIFY settingsChanged)
    Q_PROPERTY(int agentShellTimeoutSec READ agentShellTimeoutSec WRITE setAgentShellTimeoutSec NOTIFY settingsChanged)
    Q_PROPERTY(int inlineFileMaxKb READ inlineFileMaxKb WRITE setInlineFileMaxKb NOTIFY settingsChanged)

    // Auto-Compact & Hard Context Ceiling
    Q_PROPERTY(bool autoCompactEnabled READ autoCompactEnabled WRITE setAutoCompactEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int autoCompactThresholdPercent READ autoCompactThresholdPercent WRITE setAutoCompactThresholdPercent NOTIFY settingsChanged)
    Q_PROPERTY(int autoCompactFixedTokens READ autoCompactFixedTokens WRITE setAutoCompactFixedTokens NOTIFY settingsChanged)
    Q_PROPERTY(bool autoCompactSaveToMemory READ autoCompactSaveToMemory WRITE setAutoCompactSaveToMemory NOTIFY settingsChanged)
    Q_PROPERTY(int autoCompactKeepRecentMessages READ autoCompactKeepRecentMessages WRITE setAutoCompactKeepRecentMessages NOTIFY settingsChanged)

    // STT (whisper.cpp CPU on-demand)
    Q_PROPERTY(QString sttModel READ sttModel WRITE setSttModel NOTIFY settingsChanged)
    Q_PROPERTY(QString sttLanguage READ sttLanguage WRITE setSttLanguage NOTIFY settingsChanged)
    Q_PROPERTY(QString sttDeviceId READ sttDeviceId WRITE setSttDeviceId NOTIFY settingsChanged)
    Q_PROPERTY(int sttUnloadTimeoutSec READ sttUnloadTimeoutSec WRITE setSttUnloadTimeoutSec NOTIFY settingsChanged)
    Q_PROPERTY(bool sttAutoSend READ sttAutoSend WRITE setSttAutoSend NOTIFY settingsChanged)
    Q_PROPERTY(bool sttPushToTalk READ sttPushToTalk WRITE setSttPushToTalk NOTIFY settingsChanged)
    Q_PROPERTY(QString sttShortcut READ sttShortcut WRITE setSttShortcut NOTIFY settingsChanged)

    // Web Search (no browser)
    Q_PROPERTY(QString webProvider READ webProvider WRITE setWebProvider NOTIFY settingsChanged)
    Q_PROPERTY(QString searxngUrl READ searxngUrl WRITE setSearxngUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString braveApiKey READ braveApiKey WRITE setBraveApiKey NOTIFY settingsChanged)
    Q_PROPERTY(QString tavilyApiKey READ tavilyApiKey WRITE setTavilyApiKey NOTIFY settingsChanged)

    // Auto update check
    Q_PROPERTY(bool autoCheckUpdates READ autoCheckUpdates WRITE setAutoCheckUpdates NOTIFY settingsChanged)

public:
    explicit AppSettings(const QString& defaultBaseDir,
                         const QString& defaultDataDir,
                         QObject* parent = nullptr);

    static bool peekSoftwareRender(const QString& dataDir);

    void load();
    Q_INVOKABLE void save();

    QString settingsFilePath() const;
    QString databasePath() const;
    QString attachmentsCacheDir() const;
    QString memoriesExportDir() const;
    QString whisperBinaryPath() const;
    QString whisperModelPath() const;
    QString basaltBinaryPath() const;
    QString basaltBenchBinaryPath() const;
    QString basaltRepoDir() const;
    QString venvPythonPath() const;
    QString logFilePath() const;

    QString baseDir() const { return m_baseDir; }
    void setBaseDir(const QString& v);

    QString dataDir() const { return m_dataDir; }
    void setDataDir(const QString& v);

    QString modelsDir() const;
    QString scriptsDir() const;
    QString configsDir() const;
    QString benchmarksDir() const;
    QString cacheDir() const;
    QString sttDir() const;
    QString backupsDir() const;
    QString exportsDir() const;
    void setExportsDir(const QString& v);

    QString repoDir() const { return m_repoDir; }
    void setRepoDir(const QString& v);

    QString backupMirrorDir() const { return m_backupMirrorDir; }
    void setBackupMirrorDir(const QString& v);

    bool softwareRender() const { return m_softwareRender; }
    void setSoftwareRender(bool v);

    bool softwareRenderActive() const { return m_softwareRenderActive; }
    void setSoftwareRenderActive(bool v);

    bool kwinBlurSupported() const { return m_kwinBlurSupported; }
    void setKwinBlurSupported(bool v);

    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& v);

    QString accentColor() const { return m_accentColor; }
    void setAccentColor(const QString& v);

    double glassOpacity() const { return m_glassOpacity; }
    void setGlassOpacity(double v);

    bool kwinBlurEnabled() const { return m_kwinBlurEnabled; }
    void setKwinBlurEnabled(bool v);

    Q_INVOKABLE void resetThemeDefaults();
    Q_INVOKABLE void resetSamplingDefaults();
    Q_INVOKABLE void resetSamplingDefaultsForEngine(const QString& engine, const QString& effort = QString());

    bool isRemote() const { return m_isRemote; }
    void setIsRemote(bool v);

    QString serverHost() const { return m_serverHost; }
    void setServerHost(const QString& v);

    int serverPort() const { return m_serverPort; }
    void setServerPort(int v);

    QString apiKey() const { return m_apiKey; }
    void setApiKey(const QString& v);

    QString modelAlias() const { return m_modelAlias; }
    void setModelAlias(const QString& v);

    QString serverBaseUrl() const;
    bool isLocalHostConnection() const;

    QString hubUrl() const { return m_hubUrl; }
    void setHubUrl(const QString& v);

    QString hubToken() const { return m_hubToken; }
    void setHubToken(const QString& v);

    QString defaultChatEngine() const { return m_defaultChatEngine; }
    void setDefaultChatEngine(const QString& v);

    QString lastActiveLlmEngine() const { return m_lastActiveLlmEngine; }
    void setLastActiveLlmEngine(const QString& v);

    QString studioPrefsJson() const { return m_studioPrefsJson; }
    void setStudioPrefsJson(const QString& v);

    QString studioImageOutDir() const;
    void setStudioImageOutDir(const QString& v);
    QString studioVideoOutDir() const;
    void setStudioVideoOutDir(const QString& v);
    QString studioMusicOutDir() const;
    void setStudioMusicOutDir(const QString& v);
    QString studioSfxOutDir() const;
    void setStudioSfxOutDir(const QString& v);
    QString studioVoiceOutDir() const;
    void setStudioVoiceOutDir(const QString& v);
    QString voiceApiUrl() const { return m_voiceApiUrl; }
    void setVoiceApiUrl(const QString& v);
    QString voiceDefaultLanguage() const { return m_voiceDefaultLanguage; }
    void setVoiceDefaultLanguage(const QString& v);
    int voiceDefaultSampleRate() const { return m_voiceDefaultSampleRate; }
    void setVoiceDefaultSampleRate(int v);
    Q_INVOKABLE void resetStudioOutDir(const QString& kind);

    double temperature() const { return m_temperature; }
    void setTemperature(double v);

    double topP() const { return m_topP; }
    void setTopP(double v);

    int topK() const { return m_topK; }
    void setTopK(int v);

    int maxTokens() const { return m_maxTokens; }
    void setMaxTokens(int v);

    QString defaultEffort() const { return m_defaultEffort; }
    void setDefaultEffort(const QString& v);

    int defaultContextLimit() const { return m_defaultContextLimit; }
    void setDefaultContextLimit(int v);

    QString defaultExecutionMode() const { return m_defaultExecutionMode; }
    void setDefaultExecutionMode(const QString& v);

    bool defaultWebSearch() const { return m_defaultWebSearch; }
    void setDefaultWebSearch(bool v);

    bool directStyleNoEmoji() const { return m_directStyleNoEmoji; }
    void setDirectStyleNoEmoji(bool v);

    bool autoOpenInspector() const { return m_autoOpenInspector; }
    void setAutoOpenInspector(bool v);

    bool artifactsEnabled() const { return m_artifactsEnabled; }
    void setArtifactsEnabled(bool v);

    bool defaultMarkdownSummary() const { return m_defaultMarkdownSummary; }
    void setDefaultMarkdownSummary(bool v);

    bool agentStepLimitEnabled() const { return m_agentStepLimitEnabled; }
    void setAgentStepLimitEnabled(bool v);

    int agentMaxSteps() const { return m_agentMaxSteps; }
    void setAgentMaxSteps(int v);

    int agentShellTimeoutSec() const { return m_agentShellTimeoutSec; }
    void setAgentShellTimeoutSec(int v);

    int inlineFileMaxKb() const { return m_inlineFileMaxKb; }
    void setInlineFileMaxKb(int v);

    bool autoCompactEnabled() const { return m_autoCompactEnabled; }
    void setAutoCompactEnabled(bool v);

    int autoCompactThresholdPercent() const { return m_autoCompactThresholdPercent; }
    void setAutoCompactThresholdPercent(int v);

    int autoCompactFixedTokens() const { return m_autoCompactFixedTokens; }
    void setAutoCompactFixedTokens(int v);

    bool autoCompactSaveToMemory() const { return m_autoCompactSaveToMemory; }
    void setAutoCompactSaveToMemory(bool v);

    int autoCompactKeepRecentMessages() const { return m_autoCompactKeepRecentMessages; }
    void setAutoCompactKeepRecentMessages(int v);

    QString sttModel() const { return m_sttModel; }
    void setSttModel(const QString& v);

    QString sttLanguage() const { return m_sttLanguage; }
    void setSttLanguage(const QString& v);

    QString sttDeviceId() const { return m_sttDeviceId; }
    void setSttDeviceId(const QString& v);

    int sttUnloadTimeoutSec() const { return m_sttUnloadTimeoutSec; }
    void setSttUnloadTimeoutSec(int v);

    bool sttAutoSend() const { return m_sttAutoSend; }
    void setSttAutoSend(bool v);

    bool sttPushToTalk() const { return m_sttPushToTalk; }
    void setSttPushToTalk(bool v);

    QString sttShortcut() const { return m_sttShortcut; }
    void setSttShortcut(const QString& v);

    QString webProvider() const { return m_webProvider; }
    void setWebProvider(const QString& v);

    QString searxngUrl() const { return m_searxngUrl; }
    void setSearxngUrl(const QString& v);

    QString braveApiKey() const { return m_braveApiKey; }
    void setBraveApiKey(const QString& v);

    QString tavilyApiKey() const { return m_tavilyApiKey; }
    void setTavilyApiKey(const QString& v);

    bool autoCheckUpdates() const { return m_autoCheckUpdates; }
    void setAutoCheckUpdates(bool v);

signals:
    void settingsChanged();
    void runtimeInfoChanged();

private:
    QString m_baseDir;
    QString m_dataDir;
    QString m_repoDir;
    QString m_backupMirrorDir;
    QString m_exportsDir;

    bool m_softwareRender = false;
    bool m_softwareRenderActive = false;
    bool m_kwinBlurSupported = false;
    QString m_themeMode = QStringLiteral("liquid_glass");
    QString m_accentColor = QStringLiteral("#D97757");
    double m_glassOpacity = 0.78;
    bool m_kwinBlurEnabled = true;

    bool m_isRemote = false;
    QString m_serverHost = QStringLiteral("127.0.0.1");
    int m_serverPort = 8080;
    QString m_apiKey = QStringLiteral("sk-local");
    QString m_modelAlias = QStringLiteral("local");
    QString m_hubUrl = QStringLiteral("http://127.0.0.1:8079");
    QString m_hubToken;
    QString m_defaultChatEngine = QStringLiteral("ask");
    QString m_lastActiveLlmEngine = QStringLiteral("qwen4");
    QString m_studioPrefsJson;
    QString m_studioImageOutDir;
    QString m_studioVideoOutDir;
    QString m_studioMusicOutDir;
    QString m_studioSfxOutDir;
    QString m_studioVoiceOutDir;
    QString m_voiceApiUrl;
    QString m_voiceDefaultLanguage = QStringLiteral("Portuguese");
    int m_voiceDefaultSampleRate = 48000;

    double m_temperature = 0.60;
    double m_topP = 0.90;
    int m_topK = 20;
    int m_maxTokens = 0; // 0 = ilimitado (usa toda a janela de contexto restante do modelo)
    QString m_defaultEffort = QStringLiteral("high");
    int m_defaultContextLimit = 262144;
    QString m_defaultExecutionMode = QStringLiteral("agent");
    bool m_defaultWebSearch = false;
    bool m_directStyleNoEmoji = true;
    bool m_autoOpenInspector = true;
    bool m_artifactsEnabled = true;
    bool m_defaultMarkdownSummary = false;
    bool m_agentStepLimitEnabled = false;
    int m_agentMaxSteps = 25;
    int m_agentShellTimeoutSec = 60;
    int m_inlineFileMaxKb = 64;
    bool m_autoCompactEnabled = true;
    int m_autoCompactThresholdPercent = 88;
    int m_autoCompactFixedTokens = 0;
    bool m_autoCompactSaveToMemory = true;
    int m_autoCompactKeepRecentMessages = 4;
    bool m_samplingMigratedV104 = true;

    QString m_sttModel = QStringLiteral("small-q5_1");
    QString m_sttLanguage = QStringLiteral("pt");
    QString m_sttDeviceId;
    int m_sttUnloadTimeoutSec = 0;
    bool m_sttAutoSend = false;
    bool m_sttPushToTalk = false;
    QString m_sttShortcut = QStringLiteral("Ctrl+Shift+M");

    QString m_webProvider = QStringLiteral("ddg");
    QString m_searxngUrl = QStringLiteral("http://127.0.0.1:8888");
    QString m_braveApiKey;
    QString m_tavilyApiKey;

    bool m_autoCheckUpdates = false;
};

} // namespace dfdx
