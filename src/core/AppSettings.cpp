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

    m_temperature = o.value(QStringLiteral("temperature")).toDouble(m_temperature);
    m_topP = o.value(QStringLiteral("topP")).toDouble(m_topP);
    m_topK = o.value(QStringLiteral("topK")).toInt(m_topK);
    m_maxTokens = o.value(QStringLiteral("maxTokens")).toInt(m_maxTokens);
    m_defaultEffort = o.value(QStringLiteral("defaultEffort")).toString(m_defaultEffort);
    m_defaultContextLimit = o.value(QStringLiteral("defaultContextLimit")).toInt(m_defaultContextLimit);
    m_defaultExecutionMode = o.value(QStringLiteral("defaultExecutionMode")).toString(m_defaultExecutionMode);
    m_defaultWebSearch = o.value(QStringLiteral("defaultWebSearch")).toBool(m_defaultWebSearch);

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
    o.insert(QStringLiteral("temperature"), m_temperature);
    o.insert(QStringLiteral("topP"), m_topP);
    o.insert(QStringLiteral("topK"), m_topK);
    o.insert(QStringLiteral("maxTokens"), m_maxTokens);
    o.insert(QStringLiteral("defaultEffort"), m_defaultEffort);
    o.insert(QStringLiteral("defaultContextLimit"), m_defaultContextLimit);
    o.insert(QStringLiteral("defaultExecutionMode"), m_defaultExecutionMode);
    o.insert(QStringLiteral("defaultWebSearch"), m_defaultWebSearch);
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
void AppSettings::setIsRemote(bool v) { SET_AND_SAVE(m_isRemote, v) }
void AppSettings::setServerHost(const QString& v) { SET_AND_SAVE(m_serverHost, v) }
void AppSettings::setServerPort(int v) { SET_AND_SAVE(m_serverPort, v) }
void AppSettings::setApiKey(const QString& v) { SET_AND_SAVE(m_apiKey, v) }
void AppSettings::setModelAlias(const QString& v) { SET_AND_SAVE(m_modelAlias, v) }
void AppSettings::setTemperature(double v) { SET_AND_SAVE(m_temperature, v) }
void AppSettings::setTopP(double v) { SET_AND_SAVE(m_topP, v) }
void AppSettings::setTopK(int v) { SET_AND_SAVE(m_topK, v) }
void AppSettings::setMaxTokens(int v) { SET_AND_SAVE(m_maxTokens, v) }
void AppSettings::setDefaultEffort(const QString& v) { SET_AND_SAVE(m_defaultEffort, v) }
void AppSettings::setDefaultContextLimit(int v) { SET_AND_SAVE(m_defaultContextLimit, v) }
void AppSettings::setDefaultExecutionMode(const QString& v) { SET_AND_SAVE(m_defaultExecutionMode, v) }
void AppSettings::setDefaultWebSearch(bool v) { SET_AND_SAVE(m_defaultWebSearch, v) }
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
