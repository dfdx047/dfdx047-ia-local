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
    Q_PROPERTY(QVariantList availableUpdates READ availableUpdates NOTIFY updatesChanged)
    Q_PROPERTY(QString updateSummary READ updateSummary NOTIFY updatesChanged)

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
    QVariantList availableUpdates() const { return m_availableUpdates; }
    QString updateSummary() const { return m_updateSummary; }

    QString appCommit() const { return m_appCommit; }
    QString changelogText() const { return m_changelogText; }
    bool busy() const { return m_busy; }
    QString liveLog() const { return m_liveLog; }

    Q_INVOKABLE void refreshLocalInfo();
    Q_INVOKABLE void checkBasaltUpdates();
    Q_INVOKABLE void applyBasaltUpdate();
    Q_INVOKABLE void rebuildAndReinstallApp();
    Q_INVOKABLE void clearLog();

signals:
    void stateChanged();
    void updatesChanged();
    void busyChanged();
    void logChanged();

private:
    void syncAutoCheckTimer();
    void appendLog(const QString& text);
    QString readGitHead(const QString& repoPath) const;

    AppSettings* m_settings = nullptr;
    QTimer m_periodicTimer;
    QProcess* m_proc = nullptr;

    QString m_basaltCommit;
    QString m_basaltCommitTitle;
    QString m_lastCheckedAt;
    bool m_hasUpdates = false;
    QVariantList m_availableUpdates;
    QString m_updateSummary;

    QString m_appCommit;
    QString m_changelogText;
    bool m_busy = false;
    QString m_liveLog;
};

} // namespace dfdx
