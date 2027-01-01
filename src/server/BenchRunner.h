// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "core/Database.h"
#include "platform/PlatformBridge.h"
#include "server/BenchParser.h"

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>

namespace dfdx {

class BenchRunner : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList runs READ runs NOTIFY runsChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString liveOutput READ liveOutput NOTIFY outputChanged)
    Q_PROPERTY(bool offerRestartServer READ offerRestartServer NOTIFY offerRestartChanged)

public:
    explicit BenchRunner(AppSettings* settings,
                         Database* db,
                         PlatformBridge* platform,
                         QObject* parent = nullptr);

    QVariantList runs() const { return m_runs; }
    bool running() const { return m_running; }
    QString liveOutput() const { return m_liveOutput; }
    bool offerRestartServer() const { return m_offerRestartServer; }

    Q_INVOKABLE void reloadRuns();
    Q_INVOKABLE void startBenchmark(const QString& label,
                                    const QString& prefillDepth = QStringLiteral("16384"),
                                    const QString& modelPreset = QStringLiteral("auto"));
    Q_INVOKABLE void abortBenchmark();
    Q_INVOKABLE void dismissRestartPrompt();

signals:
    void runsChanged();
    void runningChanged();
    void outputChanged();
    void offerRestartChanged();

private:
    void launchBenchProcess();
    void sampleHardware();
    void appendOut(const QString& txt);

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    PlatformBridge* m_platform = nullptr;

    QVariantList m_runs;
    bool m_running = false;
    bool m_offerRestartServer = false;
    QString m_liveOutput;
    QString m_activeOutDir;
    QString m_activePrefill;
    QString m_activeModelPreset = QStringLiteral("qwen4");
    QProcess* m_proc = nullptr;
    QTimer m_sampleTimer;
    quint64 m_peakVramMiB = 0;
    quint64 m_peakRamMiB = 0;
};

} // namespace dfdx
