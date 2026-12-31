// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "platform/LinuxPlatform.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>

namespace dfdx {

QString LinuxPlatform::platformName() const
{
    return QStringLiteral("Linux (Wayland/X11)");
}

QString LinuxPlatform::defaultBaseDir() const
{
    const QString envBase = qEnvironmentVariable("DFDX047_BASE_DIR");
    if (!envBase.isEmpty() && QDir(envBase).exists()) {
        return envBase;
    }
    const QString standardBase = QStringLiteral("/mnt/jogos/IA Local");
    if (QDir(standardBase).exists()) {
        return standardBase;
    }
    return QDir::homePath() + QStringLiteral("/IA Local");
}

QString LinuxPlatform::defaultDataDir() const
{
    const QString envData = qEnvironmentVariable("DFDX047_DATA_DIR");
    if (!envData.isEmpty()) {
        return envData;
    }
    const QString repoData = defaultBaseDir() + QStringLiteral("/app/dfdx047/data");
    if (QDir(defaultBaseDir() + QStringLiteral("/app/dfdx047")).exists()) {
        return repoData;
    }
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

SystemMemoryInfo LinuxPlatform::systemMemoryInfo() const
{
    SystemMemoryInfo info;
    QFile f(QStringLiteral("/proc/meminfo"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return info;
    }
    uint64_t memTotalKiB = 0;
    uint64_t memAvailKiB = 0;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray& line : lines) {
        if (line.startsWith("MemTotal:")) {
            const auto parts = line.simplified().split(' ');
            if (parts.size() >= 2) memTotalKiB = parts[1].toULongLong();
        } else if (line.startsWith("MemAvailable:")) {
            const auto parts = line.simplified().split(' ');
            if (parts.size() >= 2) memAvailKiB = parts[1].toULongLong();
        }
        if (memTotalKiB > 0 && memAvailKiB > 0) break;
    }
    info.totalMiB = memTotalKiB / 1024;
    info.availableMiB = memAvailKiB / 1024;
    info.usedMiB = (info.totalMiB >= info.availableMiB) ? (info.totalMiB - info.availableMiB) : 0;
    return info;
}

GpuVramInfo LinuxPlatform::gpuVramInfo() const
{
    GpuVramInfo gpu;
    QProcess proc;
    proc.start(QStringLiteral("nvidia-smi"),
               {QStringLiteral("--query-gpu=name,memory.used,memory.free,memory.total"),
                QStringLiteral("--format=csv,noheader,nounits")});
    if (!proc.waitForFinished(1500) || proc.exitCode() != 0) {
        return gpu;
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const QString firstLine = out.section('\n', 0, 0);
    const QStringList cols = firstLine.split(',');
    if (cols.size() >= 4) {
        gpu.available = true;
        gpu.name = cols[0].trimmed();
        gpu.usedMiB = cols[1].trimmed().toULongLong();
        gpu.freeMiB = cols[2].trimmed().toULongLong();
        gpu.totalMiB = cols[3].trimmed().toULongLong();
    }
    return gpu;
}

double LinuxPlatform::processRssMiB() const
{
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0.0;
    }
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray& line : lines) {
        if (line.startsWith("VmRSS:")) {
            const auto parts = line.simplified().split(' ');
            if (parts.size() >= 2) {
                return static_cast<double>(parts[1].toULongLong()) / 1024.0;
            }
        }
    }
    return 0.0;
}

bool LinuxPlatform::openExternalUrl(const QUrl& url) const
{
    return QDesktopServices::openUrl(url);
}

bool LinuxPlatform::isProcessRunning(const QString& pattern) const
{
    QProcess proc;
    proc.start(QStringLiteral("pgrep"), {QStringLiteral("-f"), pattern});
    if (!proc.waitForFinished(1000)) {
        return false;
    }
    return proc.exitCode() == 0;
}

} // namespace dfdx
