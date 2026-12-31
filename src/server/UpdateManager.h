// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>

namespace dfdx {

class UpdateManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString basaltCommit READ basaltCommit NOTIFY stateChanged)
    Q_PROPERTY(QString basaltCommitTitle READ basaltCommitTitle NOTIFY stateChanged)
    Q_PROPERTY(QString lastCheckedAt READ lastCheckedAt NOTIFY stateChanged)
    Q_PROPERTY(bool hasUpdates READ hasUpdates NOTIFY updatesChanged)
    Q_PROPERTY(bool checkFailed READ checkFailed NOTIFY updatesChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY updatesChanged)
    Q_PROPERTY(QVariantList availableUpdates READ availableUpdates NOTIFY updatesChanged)
    Q_PROPERTY(QString updateSummary READ updateSummary NOTIFY updatesChanged)

    Q_PROPERTY(bool notificationVisible READ notificationVisible NOTIFY notificationChanged)
    Q_PROPERTY(QString notificationTitle READ notificationTitle NOTIFY notificationChanged)
    Q_PROPERTY(QString notificationBody READ notificationBody NOTIFY notificationChanged)

    Q_PROPERTY(QString appCommit READ appCommit NOTIFY stateChanged)
    Q_PROPERTY(QString changelogText READ changelogText NOTIFY stateChanged)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString liveLog READ liveLog NOTIFY logChanged)

public:
    explicit UpdateManager(AppSettings* settings, QObject* parent = nullptr);

    QString basaltCommit() const { return m_basaltCommit; }
    QString basaltCommitTitle() const { return m_basaltCommitTitle; }
    QString lastCheckedAt() const { return m_lastCheckedAt; }
    bool hasUpdates() const { return m_hasUpdates; }
    bool checkFailed() const { return m_checkFailed; }
    QString lastError() const { return m_lastError; }
    QVariantList availableUpdates() const { return m_availableUpdates; }
    QString updateSummary() const { return m_updateSummary; }

    bool notificationVisible() const { return m_notificationVisible; }
    QString notificationTitle() const { return m_notificationTitle; }
    QString notificationBody() const { return m_notificationBody; }

    QString appCommit() const { return m_appCommit; }
    QString changelogText() const { return m_changelogText; }
    bool busy() const { return m_busy; }
    QString liveLog() const { return m_liveLog; }

    Q_INVOKABLE void refreshLocalInfo();
    Q_INVOKABLE void checkBasaltUpdates();
    Q_INVOKABLE void applyBasaltUpdate();
    Q_INVOKABLE void rebuildAndReinstallApp();
    Q_INVOKABLE void clearLog();
    Q_INVOKABLE void dismissNotification();

    // Parses JSON output from basalt_watch_updates.py --once --json (also used in unit/UI E2E tests)
    bool applyCheckResultJson(const QByteArray& jsonBytes, bool manualTrigger = false, bool allowDesktopNotify = true);

signals:
    void stateChanged();
    void updatesChanged();
    void notificationChanged();
    void updatesDetected(const QString& title, const QString& body);
    void busyChanged();
    void logChanged();

private:
    void syncAutoCheckTimer();
    void scheduleStartupCheck();
    void runCheckInternal(bool manualTrigger);
    void sendDesktopNotification(const QString& title, const QString& body);
    void appendLog(const QString& text);
    QString readGitHead(const QString& repoPath) const;

    AppSettings* m_settings = nullptr;
    QTimer m_periodicTimer;
    QTimer m_startupTimer;
    QProcess* m_proc = nullptr;
    bool m_startupCheckDone = false;

    QString m_basaltCommit;
    QString m_basaltCommitTitle;
    QString m_lastCheckedAt;
    bool m_hasUpdates = false;
    bool m_checkFailed = false;
    QString m_lastError;
    QVariantList m_availableUpdates;
    QString m_updateSummary;

    bool m_notificationVisible = false;
    QString m_notificationTitle;
    QString m_notificationBody;
    QString m_lastNotifiedSignature;

    QString m_appCommit;
    QString m_changelogText;
    bool m_busy = false;
    QString m_liveLog;
};

} // namespace dfdx
