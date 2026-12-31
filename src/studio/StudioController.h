// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "network/HubClient.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>

namespace dfdx {

/**
 * @brief Native Qt6 controller for the Multimodal Studio (Image & Thumbnail, Video, Music).
 * Connects directly to sd-server (/sdcpp/v1/...) and acestep-api (/release_task, /query_result, /v1/audio).
 */
class StudioController : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool busy READ busy NOTIFY jobChanged)
    Q_PROPERTY(QString activeJobKind READ activeJobKind NOTIFY jobChanged)
    Q_PROPERTY(QString jobStatusText READ jobStatusText NOTIFY jobChanged)
    Q_PROPERTY(double jobProgress READ jobProgress NOTIFY jobChanged)
    Q_PROPERTY(int elapsedMs READ elapsedMs NOTIFY jobChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY jobChanged)
    Q_PROPERTY(QString lastSeedUsed READ lastSeedUsed NOTIFY jobChanged)
    Q_PROPERTY(QString lastMetaText READ lastMetaText NOTIFY jobChanged)

    Q_PROPERTY(QStringList availableSamplers READ availableSamplers NOTIFY capabilitiesChanged)
    Q_PROPERTY(QStringList availableSchedulers READ availableSchedulers NOTIFY capabilitiesChanged)

    Q_PROPERTY(QString lastImagePath READ lastImagePath NOTIFY resultsChanged)
    Q_PROPERTY(QString lastVideoPath READ lastVideoPath NOTIFY resultsChanged)
    Q_PROPERTY(QString lastMusicPath READ lastMusicPath NOTIFY resultsChanged)
    Q_PROPERTY(QString lastSfxPath READ lastSfxPath NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList imageHistory READ imageHistory NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList videoHistory READ videoHistory NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList musicHistory READ musicHistory NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList sfxHistory READ sfxHistory NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList lastSfxBatch READ lastSfxBatch NOTIFY resultsChanged)

    Q_PROPERTY(QString prefsJson READ prefsJson NOTIFY prefsChanged)

public:
    explicit StudioController(AppSettings* settings, HubClient* hub, QObject* parent = nullptr);

    Q_INVOKABLE void refreshCapabilities();
    Q_INVOKABLE void refreshHistory();
    Q_INVOKABLE void cancelActiveJob();

    Q_INVOKABLE void generateImage(const QVariantMap& params);
    Q_INVOKABLE void generateVideo(const QVariantMap& params);
    Q_INVOKABLE void generateMusic(const QVariantMap& params);
    Q_INVOKABLE void generateSfx(const QVariantMap& params);
    Q_INVOKABLE void selectSfxFile(const QString& filePath);

    Q_INVOKABLE void openExportsFolder(const QString& kind) const;
    Q_INVOKABLE QString outputDirFor(const QString& kind) const;
    Q_INVOKABLE QString exportMusicForDaVinci(const QString& srcPath);
    Q_INVOKABLE void savePrefsJson(const QString& json);
    Q_INVOKABLE QString defaultPrefsJson() const;

    // Capability & preset helpers (exposed to QML & unit tests)
    Q_INVOKABLE static QStringList imageProfilesForMode(const QString& mode);
    Q_INVOKABLE static QString normalizeImageProfileForMode(const QString& mode, const QString& profile);
    Q_INVOKABLE static QString negativePromptPreset(const QString& presetId);
    Q_INVOKABLE static QStringList musicStyleChips();
    Q_INVOKABLE static QVariantList sfxCategoryChips();
    static int alignWanFrames(int requested);

    // Pure payload builders exposed for unit testing
    QJsonObject buildImagePayload(const QVariantMap& params) const;
    QJsonObject buildVideoPayload(const QVariantMap& params) const;
    QJsonObject buildMusicPayload(const QVariantMap& params) const;
    QJsonObject buildSfxPayload(const QVariantMap& params) const;

    // Exposed for unit testing error/timeout reset
    void simulateJobErrorForTest(const QString& statusText, const QString& err);

    bool busy() const { return m_busy; }
    QString activeJobKind() const { return m_activeJobKind; }
    QString jobStatusText() const { return m_jobStatusText; }
    double jobProgress() const { return m_jobProgress; }
    int elapsedMs() const { return m_elapsedMs; }
    QString lastError() const { return m_lastError; }
    QString lastSeedUsed() const { return m_lastSeedUsed; }
    QString lastMetaText() const { return m_lastMetaText; }

    QStringList availableSamplers() const { return m_availableSamplers; }
    QStringList availableSchedulers() const { return m_availableSchedulers; }

    QString lastImagePath() const { return m_lastImagePath; }
    QString lastVideoPath() const { return m_lastVideoPath; }
    QString lastMusicPath() const { return m_lastMusicPath; }
    QString lastSfxPath() const { return m_lastSfxPath; }
    QVariantList imageHistory() const { return m_imageHistory; }
    QVariantList videoHistory() const { return m_videoHistory; }
    QVariantList musicHistory() const { return m_musicHistory; }
    QVariantList sfxHistory() const { return m_sfxHistory; }
    QVariantList lastSfxBatch() const { return m_lastSfxBatch; }
    QString prefsJson() const;

signals:
    void jobChanged();
    void capabilitiesChanged();
    void resultsChanged();
    void prefsChanged();
    void outputReady(const QString& kind, const QString& filePath);

private:
    QString encodeFileToDataUrl(const QString& filePath) const;
    QString saveBase64File(const QString& kind, const QString& prefix, const QString& ext, const QString& b64) const;
    QVariantList scanHistory(const QString& kind, const QStringList& exts) const;
    void beginWithAutoSwitch(const QString& kind, const QString& neededEngine, const QString& neededProfile, const QVariantMap& params);
    void dispatchPendingJob();
    void dispatchImageJob(const QVariantMap& params);
    void dispatchVideoJob(const QVariantMap& params);
    void dispatchMusicJob(const QVariantMap& params);
    void dispatchSfxJob(const QVariantMap& params);
    void downloadNextSfxRemote();
    void finalizeSfxBatch(const QVariantList& items, const QString& seedStr, const QString& metaSummary);
    void pollSwitchReady();
    void pollSdJob();
    void pollMusicJob();
    void downloadMusicAudio(const QString& relOrAbsUrl, const QString& format, const QString& metaSummary, const QString& seedStr);
    void finishJob(bool ok, const QString& statusText, const QString& err = QString());

    AppSettings* m_settings = nullptr;
    HubClient* m_hub = nullptr;
    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_activeReply;
    QTimer m_pollTimer;
    QTimer m_switchWaitTimer;
    QTimer m_timeoutTimer;
    QTimer m_elapsedTimerUi;
    QElapsedTimer m_elapsed;

    bool m_busy = false;
    bool m_waitingForSwitch = false;
    int m_switchTicks = 0;
    int m_pollFailures = 0;
    QString m_pendingEngine;
    QString m_pendingProfile;
    QVariantMap m_pendingParams;

    QString m_activeJobKind;
    QString m_activeJobId;
    QString m_activeOutputExt;
    QString m_activeEndpoint;
    QString m_jobStatusText;
    double m_jobProgress = 0.0;
    int m_elapsedMs = 0;
    QString m_lastError;
    QString m_lastSeedUsed;
    QString m_lastMetaText;

    QStringList m_availableSamplers = {
        QStringLiteral("euler"), QStringLiteral("euler_a"), QStringLiteral("heun"),
        QStringLiteral("dpm2"), QStringLiteral("dpm++2s_a"), QStringLiteral("dpm++2m"),
        QStringLiteral("dpm++2mv2"), QStringLiteral("ipndm"), QStringLiteral("lcm")
    };
    QStringList m_availableSchedulers = {
        QStringLiteral("discrete"), QStringLiteral("karras"), QStringLiteral("exponential"),
        QStringLiteral("ays"), QStringLiteral("gits"), QStringLiteral("smoothstep"),
        QStringLiteral("kl_optimal"), QStringLiteral("lcm")
    };

    QString m_lastImagePath;
    QString m_lastVideoPath;
    QString m_lastMusicPath;
    QString m_lastSfxPath;
    QVariantList m_imageHistory;
    QVariantList m_videoHistory;
    QVariantList m_musicHistory;
    QVariantList m_sfxHistory;
    QVariantList m_lastSfxBatch;

    // Remote SFX download queue (Mac mini M4 -> PC LAN)
    QVariantList m_pendingSfxDownloads;
    QVariantList m_completedSfxBatch;
    QString m_pendingSfxSeed;
    QString m_pendingSfxMeta;
};

} // namespace dfdx
