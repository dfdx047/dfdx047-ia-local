// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "core/Database.h"
#include "network/LlmClient.h"
#include "platform/PlatformBridge.h"

#include <QFile>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

namespace dfdx {

class ServerManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool serverOnline READ serverOnline NOTIFY telemetryChanged)
    Q_PROPERTY(bool serverLoaded READ serverLoaded NOTIFY telemetryChanged)
    Q_PROPERTY(bool serverLoading READ serverLoading NOTIFY telemetryChanged)
    Q_PROPERTY(bool serverBusy READ serverBusy NOTIFY telemetryChanged)
    Q_PROPERTY(int loadPercent READ loadPercent NOTIFY telemetryChanged)
    Q_PROPERTY(QString activeModelName READ activeModelName NOTIFY telemetryChanged)
    Q_PROPERTY(QString detectedArchitecture READ detectedArchitecture NOTIFY telemetryChanged)
    Q_PROPERTY(QString detectedLlmEngine READ detectedLlmEngine NOTIFY telemetryChanged)
    Q_PROPERTY(int serverMaxContext READ serverMaxContext NOTIFY telemetryChanged)
    Q_PROPERTY(bool serverImagesEnabled READ serverImagesEnabled NOTIFY telemetryChanged)
    Q_PROPERTY(double currentTokPerSec READ currentTokPerSec NOTIFY telemetryChanged)

    Q_PROPERTY(QString gpuName READ gpuName NOTIFY telemetryChanged)
    Q_PROPERTY(quint64 vramUsedMiB READ vramUsedMiB NOTIFY telemetryChanged)
    Q_PROPERTY(quint64 vramTotalMiB READ vramTotalMiB NOTIFY telemetryChanged)
    Q_PROPERTY(quint64 ramUsedMiB READ ramUsedMiB NOTIFY telemetryChanged)
    Q_PROPERTY(quint64 ramTotalMiB READ ramTotalMiB NOTIFY telemetryChanged)
    Q_PROPERTY(double appRssMiB READ appRssMiB NOTIFY telemetryChanged)

    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    Q_PROPERTY(QString currentLogPath READ currentLogPath NOTIFY logChanged)
    Q_PROPERTY(QString statusBanner READ statusBanner NOTIFY statusBannerChanged)
    Q_PROPERTY(QString lastTrimStatus READ lastTrimStatus NOTIFY trimStatusChanged)
    Q_PROPERTY(bool lastTrimOk READ lastTrimOk NOTIFY trimStatusChanged)
    Q_PROPERTY(bool operationInProgress READ operationInProgress NOTIFY operationChanged)

public:
    explicit ServerManager(AppSettings* settings,
                           Database* db,
                           PlatformBridge* platform,
                           LlmClient* client,
                           QObject* parent = nullptr);

    Q_INVOKABLE void setWindowActive(bool active);
    Q_INVOKABLE void refreshNow();
    Q_INVOKABLE void startServer();
    Q_INVOKABLE void stopServer();
    Q_INVOKABLE void restartServer();
    Q_INVOKABLE void trimVram();
    Q_INVOKABLE void clearLogView();

    bool serverOnline() const { return m_serverOnline; }
    bool serverLoaded() const { return m_serverLoaded; }
    bool serverLoading() const { return m_serverLoading; }
    bool serverBusy() const { return m_serverBusy; }
    int loadPercent() const { return m_loadPercent; }
    QString activeModelName() const { return m_activeModelName; }
    QString detectedArchitecture() const { return m_detectedArchitecture; }
    QString detectedLlmEngine() const;
    int serverMaxContext() const { return m_serverMaxContext; }
    bool serverImagesEnabled() const { return m_serverImagesEnabled; }
    double currentTokPerSec() const { return m_currentTokPerSec; }

    QString gpuName() const { return m_gpuName; }
    quint64 vramUsedMiB() const { return m_vramUsedMiB; }
    quint64 vramTotalMiB() const { return m_vramTotalMiB; }
    quint64 ramUsedMiB() const { return m_ramUsedMiB; }
    quint64 ramTotalMiB() const { return m_ramTotalMiB; }
    double appRssMiB() const { return m_appRssMiB; }

    QString logText() const;
    QString currentLogPath() const { return m_currentLogPath.isEmpty() && m_settings ? m_settings->logFilePath() : m_currentLogPath; }
    QString statusBanner() const { return m_statusBanner; }
    QString lastTrimStatus() const { return m_lastTrimStatus; }
    bool lastTrimOk() const { return m_lastTrimOk; }
    bool operationInProgress() const { return m_operationInProgress; }

signals:
    void telemetryChanged();
    void logChanged();
    void statusBannerChanged();
    void trimStatusChanged();
    void operationChanged();

private slots:
    void onPollTick();

private:
    void tailLogFile();
    QString resolveActiveLogPath() const;
    void launchActiveLocalProfile();
    void setStatusBanner(const QString& msg);

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    PlatformBridge* m_platform = nullptr;
    LlmClient* m_client = nullptr;

    QTimer m_pollTimer;
    bool m_windowActive = true;
    bool m_operationInProgress = false;

    bool m_serverOnline = false;
    bool m_serverLoaded = false;
    bool m_serverLoading = false;
    bool m_serverBusy = false;
    int m_loadPercent = 0;
    QString m_activeModelName;
    QString m_detectedArchitecture;
    int m_serverMaxContext = 262144;
    bool m_serverImagesEnabled = true;
    double m_currentTokPerSec = 0.0;

    QString m_gpuName;
    quint64 m_vramUsedMiB = 0;
    quint64 m_vramTotalMiB = 16376;
    quint64 m_ramUsedMiB = 0;
    quint64 m_ramTotalMiB = 30720;
    double m_appRssMiB = 0.0;

    QString m_statusBanner;
    QString m_lastTrimStatus;
    bool m_lastTrimOk = false;
    QString m_currentLogPath;
    qint64 m_logOffset = 0;
    QStringList m_logLines;
    static constexpr int MaxLogLines = 400;
};

} // namespace dfdx
