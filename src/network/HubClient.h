// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QVariantList>

namespace dfdx {

/**
 * @brief Lightweight HTTP client for dfdx047-hub (local 127.0.0.1:8079 or remote Mac->PC LAN).
 * Provides live active-engine status, 1-click switching, stopping, and unified updates.
 */
class HubClient : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool reachable READ reachable NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(bool switching READ switching NOTIFY statusChanged)
    Q_PROPERTY(QString activeEngine READ activeEngine NOTIFY statusChanged)
    Q_PROPERTY(QString activeProfile READ activeProfile NOTIFY statusChanged)
    Q_PROPERTY(QString activeLabel READ activeLabel NOTIFY statusChanged)
    Q_PROPERTY(int activePort READ activePort NOTIFY statusChanged)
    Q_PROPERTY(bool activeHealthy READ activeHealthy NOTIFY statusChanged)
    Q_PROPERTY(bool activeLoading READ activeLoading NOTIFY statusChanged)
    Q_PROPERTY(int gpuUsedMiB READ gpuUsedMiB NOTIFY statusChanged)
    Q_PROPERTY(int gpuTotalMiB READ gpuTotalMiB NOTIFY statusChanged)
    Q_PROPERTY(int gpuTempC READ gpuTempC NOTIFY statusChanged)
    Q_PROPERTY(int ramUsedMiB READ ramUsedMiB NOTIFY statusChanged)
    Q_PROPERTY(int ramTotalMiB READ ramTotalMiB NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY statusChanged)
    Q_PROPERTY(QString lastAction READ lastAction NOTIFY statusChanged)
    Q_PROPERTY(QString resolvedToken READ resolvedToken NOTIFY statusChanged)

    Q_PROPERTY(QVariantList catalog READ catalog NOTIFY catalogChanged)
    Q_PROPERTY(QVariantList unifiedEngines READ unifiedEngines NOTIFY updatesChanged)
    Q_PROPERTY(int unifiedUpdatesCount READ unifiedUpdatesCount NOTIFY updatesChanged)
    Q_PROPERTY(QString unifiedCheckedAt READ unifiedCheckedAt NOTIFY updatesChanged)
    Q_PROPERTY(bool unifiedApplying READ unifiedApplying NOTIFY updatesChanged)
    Q_PROPERTY(QString unifiedApplyTarget READ unifiedApplyTarget NOTIFY updatesChanged)
    Q_PROPERTY(QString unifiedApplyLog READ unifiedApplyLog NOTIFY updatesChanged)
    Q_PROPERTY(QString unifiedError READ unifiedError NOTIFY updatesChanged)

public:
    explicit HubClient(AppSettings* settings, QObject* parent = nullptr);

    Q_INVOKABLE void setWindowActive(bool active);
    Q_INVOKABLE void refreshStatus();
    Q_INVOKABLE void refreshCatalog();
    Q_INVOKABLE void switchEngine(const QString& engine, const QString& profile = QString());
    Q_INVOKABLE void stopAllEngines();
    Q_INVOKABLE void refreshUnifiedUpdates();
    Q_INVOKABLE void checkUnifiedUpdates();
    Q_INVOKABLE void applyUnifiedUpdate(const QString& target);

    Q_INVOKABLE QString endpointForEngine(const QString& engine) const;

    bool reachable() const { return m_reachable; }
    bool busy() const { return m_busy; }
    bool switching() const { return m_switching; }
    QString activeEngine() const { return m_activeEngine; }
    QString activeProfile() const { return m_activeProfile; }
    QString activeLabel() const;
    int activePort() const { return m_activePort; }
    bool activeHealthy() const { return m_activeHealthy; }
    bool activeLoading() const { return m_activeLoading; }
    int gpuUsedMiB() const { return m_gpuUsedMiB; }
    int gpuTotalMiB() const { return m_gpuTotalMiB; }
    int gpuTempC() const { return m_gpuTempC; }
    int ramUsedMiB() const { return m_ramUsedMiB; }
    int ramTotalMiB() const { return m_ramTotalMiB; }
    QString lastError() const { return m_lastError; }
    QString lastAction() const { return m_lastAction; }
    QString resolvedToken() const;

    QVariantList catalog() const { return m_catalog; }
    QVariantList unifiedEngines() const { return m_unifiedEngines; }
    int unifiedUpdatesCount() const { return m_unifiedUpdatesCount; }
    QString unifiedCheckedAt() const { return m_unifiedCheckedAt; }
    bool unifiedApplying() const { return m_unifiedApplying; }
    QString unifiedApplyTarget() const { return m_unifiedApplyTarget; }
    QString unifiedApplyLog() const { return m_unifiedApplyLog; }
    QString unifiedError() const { return m_unifiedError; }

    // Exposed for unit tests
    bool applyStatusJson(const QByteArray& jsonBytes);
    bool applyCatalogJson(const QByteArray& jsonBytes);
    bool applyUpdatesJson(const QByteArray& jsonBytes);

signals:
    void statusChanged();
    void catalogChanged();
    void updatesChanged();
    void switchFinished(bool ok, const QString& message);

private:
    QNetworkRequest makeRequest(const QString& path) const;
    QString baseUrl() const;
    void setBusy(bool v);

    AppSettings* m_settings = nullptr;
    QString m_lastHubUrl;
    QString m_lastHubToken;
    QNetworkAccessManager m_nam;
    QTimer m_pollTimer;
    bool m_windowActive = true;
    bool m_statusReqInFlight = false;
    bool m_busy = false;

    bool m_reachable = false;
    bool m_switching = false;
    QString m_activeEngine = QStringLiteral("offline");
    QString m_activeProfile;
    int m_activePort = 0;
    bool m_activeHealthy = false;
    bool m_activeLoading = false;
    int m_gpuUsedMiB = 0;
    int m_gpuTotalMiB = 16376;
    int m_gpuTempC = 0;
    int m_ramUsedMiB = 0;
    int m_ramTotalMiB = 30720;
    QString m_lastError;
    QString m_lastAction;

    QVariantList m_catalog;
    QVariantList m_unifiedEngines;
    int m_unifiedUpdatesCount = 0;
    QString m_unifiedCheckedAt;
    bool m_unifiedApplying = false;
    QString m_unifiedApplyTarget;
    QString m_unifiedApplyLog;
    QString m_unifiedError;
};

} // namespace dfdx
