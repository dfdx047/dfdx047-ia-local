// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/BenchRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace dfdx {

BenchRunner::BenchRunner(AppSettings* settings,
                         Database* db,
                         PlatformBridge* platform,
                         QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
    , m_platform(platform)
{
    m_sampleTimer.setInterval(500);
    connect(&m_sampleTimer, &QTimer::timeout, this, &BenchRunner::sampleHardware);
}

void BenchRunner::reloadRuns()
{
    const auto parsed = BenchParser::scanDirectory(m_settings->benchmarksDir());
    m_runs = BenchParser::toVariantList(parsed);
    emit runsChanged();
}

void BenchRunner::appendOut(const QString& txt)
{
    m_liveOutput += txt;
    if (m_liveOutput.size() > 65536) {
        m_liveOutput = m_liveOutput.right(49152);
    }
    emit outputChanged();
}

void BenchRunner::sampleHardware()
{
    const auto mem = m_platform->systemMemoryInfo();
    const auto gpu = m_platform->gpuVramInfo();
    if (mem.usedMiB > m_peakRamMiB) m_peakRamMiB = mem.usedMiB;
    if (gpu.available && gpu.usedMiB > m_peakVramMiB) m_peakVramMiB = gpu.usedMiB;
}

void BenchRunner::startBenchmark(const QString& label, const QString& prefillDepth, const QString& modelPreset)
{
    if (m_running) return;
    if (!QFileInfo::exists(m_settings->basaltBenchBinaryPath())) {
        appendOut(QStringLiteral("[Erro] basalt-bench não encontrado em %1\n").arg(m_settings->basaltBenchBinaryPath()));
        return;
    }

    const QString cleanLabel = label.trimmed().isEmpty()
        ? QStringLiteral("bench_%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")))
        : label.trimmed().replace(QLatin1Char(' '), QLatin1Char('_'));

    m_activeOutDir = m_settings->benchmarksDir() + QStringLiteral("/dfdx047/") + cleanLabel;
    QDir().mkpath(m_activeOutDir);
    m_activePrefill = prefillDepth.trimmed().isEmpty() ? QStringLiteral("16384") : prefillDepth.trimmed();
    m_activeModelPreset = modelPreset.trimmed().toLower();

    m_liveOutput.clear();
    m_offerRestartServer = false;
    emit offerRestartChanged();
    emit outputChanged();

    m_running = true;
    emit runningChanged();
    appendOut(QStringLiteral("[DFDX047] Pausando servidor ativo via ia-stop antes do benchmark...\n"));

    auto* stopProc = new QProcess(this);
    const QString stopScript = m_settings->scriptsDir() + QStringLiteral("/ia-stop");
    connect(stopProc, &QProcess::finished, this, [this, stopProc](int, QProcess::ExitStatus) {
        stopProc->deleteLater();
        launchBenchProcess();
    });
    if (QFileInfo::exists(stopScript)) {
        stopProc->start(stopScript, {});
    } else {
        stopProc->deleteLater();
        launchBenchProcess();
    }
}

void BenchRunner::launchBenchProcess()
{
    const auto activeOpt = m_db->getActiveServerProfile();
    QString modelPath = m_settings->modelsDir() + QStringLiteral("/Qwen4-35B-A3B-UD-Q5_K_XL-engramQ8.basalt");
    int maxCtx = 262144;
    QString kv = QStringLiteral("int8");
    int ramRes = 3072;
    QString pleIo = QStringLiteral("direct");
    bool resExp = true;
    QString drafter = QStringLiteral("dflash2");
    int spec = 8;

    const bool useGlimmer = (m_activeModelPreset == QStringLiteral("glimmer"))
        || (m_activeModelPreset == QStringLiteral("auto") && activeOpt.has_value()
            && activeOpt->modelPath.contains(QStringLiteral("Muse-Glimmer"), Qt::CaseInsensitive));

    QStringList args;
    if (useGlimmer) {
        modelPath = m_settings->modelsDir() + QStringLiteral("/Muse-Glimmer-1.5-30B-STQ-3.00bpw-Attn3.50.basalt");
        args << QStringLiteral("--model") << modelPath
             << QStringLiteral("--logs") << m_activeOutDir
             << QStringLiteral("-p") << m_activePrefill
             << QStringLiteral("-t") << QStringLiteral("conv,struct,prose")
             << QStringLiteral("--seed") << QStringLiteral("42")
             << QStringLiteral("--")
             << QStringLiteral("--max-context") << QStringLiteral("262144")
             << QStringLiteral("--kv") << QStringLiteral("int8")
             << QStringLiteral("--kv-resident") << QStringLiteral("auto")
             << QStringLiteral("--spec") << QStringLiteral("16");
    } else {
        if (activeOpt.has_value() && !activeOpt->modelPath.isEmpty()
            && !activeOpt->modelPath.contains(QStringLiteral("Muse-Glimmer"), Qt::CaseInsensitive)) {
            modelPath = activeOpt->modelPath;
            maxCtx = activeOpt->maxContext;
            kv = activeOpt->kvCache;
            ramRes = activeOpt->ramReserveMiB;
            pleIo = activeOpt->pleIo;
            resExp = activeOpt->residentExperts;
            drafter = activeOpt->drafter;
            spec = activeOpt->specTokens;
        }

        args << QStringLiteral("--model") << modelPath
             << QStringLiteral("--logs") << m_activeOutDir
             << QStringLiteral("-p") << m_activePrefill
             << QStringLiteral("-t") << QStringLiteral("conv,struct,prose")
             << QStringLiteral("--seed") << QStringLiteral("42")
             << QStringLiteral("--")
             << QStringLiteral("--max-context") << QString::number(maxCtx)
             << QStringLiteral("--kv") << kv
             << QStringLiteral("--ple-io") << pleIo
             << QStringLiteral("--ram-reserve-mib") << QString::number(ramRes);

        if (resExp) args << QStringLiteral("--resident-experts");
        if (!drafter.isEmpty() && drafter != QStringLiteral("none")) {
            args << QStringLiteral("--drafter") << drafter << QStringLiteral("--spec") << QString::number(spec);
        }
    }

    m_peakVramMiB = 0;
    m_peakRamMiB = 0;
    sampleHardware();
    m_sampleTimer.start();

    appendOut(QStringLiteral("[DFDX047] Executando basalt-bench em %1...\n").arg(m_activeOutDir));
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_proc) appendOut(QString::fromUtf8(m_proc->readAllStandardOutput()));
    });
    connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        m_sampleTimer.stop();
        sampleHardware();
        m_proc->deleteLater();
        m_proc = nullptr;

        {
            QSaveFile bf(m_activeOutDir + QStringLiteral("/bench.txt"));
            if (bf.open(QIODevice::WriteOnly | QIODevice::Text)) {
                bf.write(m_liveOutput.toUtf8());
                bf.commit();
            }
            QSaveFile sf(m_activeOutDir + QStringLiteral("/summary.txt"));
            if (sf.open(QIODevice::WriteOnly | QIODevice::Text)) {
                const QString sum = QStringLiteral("PEAK_SYSTEM_VRAM_MIB=%1\nPEAK_SYSTEM_RAM_MIB=%2\n")
                                        .arg(m_peakVramMiB)
                                        .arg(m_peakRamMiB);
                sf.write(sum.toUtf8());
                sf.commit();
            }
        }

        m_running = false;
        emit runningChanged();
        m_offerRestartServer = true;
        emit offerRestartChanged();
        appendOut(QStringLiteral("\n[DFDX047] Benchmark finalizado (código %1) | Pico VRAM=%2 MiB | Pico RAM=%3 MiB\n")
                      .arg(code)
                      .arg(m_peakVramMiB)
                      .arg(m_peakRamMiB));
        reloadRuns();
    });

    m_proc->start(m_settings->basaltBenchBinaryPath(), args);
}

void BenchRunner::abortBenchmark()
{
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
    }
}

void BenchRunner::dismissRestartPrompt()
{
    if (m_offerRestartServer) {
        m_offerRestartServer = false;
        emit offerRestartChanged();
    }
}

} // namespace dfdx
