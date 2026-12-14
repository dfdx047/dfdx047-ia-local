#include "platform/MacPlatform.h"

#include <QDesktopServices>
#include <QDir>
#include <QStandardPaths>

namespace dfdx {

QString MacPlatform::platformName() const
{
    return QStringLiteral("macOS (Apple Silicon Stub)");
}

QString MacPlatform::defaultBaseDir() const
{
    // Future: use ~/IA Local or remote-only workspace config on macOS
    return QDir::homePath() + QStringLiteral("/IA Local");
}

QString MacPlatform::defaultDataDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

SystemMemoryInfo MacPlatform::systemMemoryInfo() const
{
    // Future: query sysctl hw.memsize + mach host_statistics64 for Unified Memory pressure
    return SystemMemoryInfo{};
}

GpuVramInfo MacPlatform::gpuVramInfo() const
{
    // Future: Metal / IOKit Unified Memory budget (or remote telemetry endpoint)
    GpuVramInfo info;
    info.available = false;
    info.name = QStringLiteral("Apple Silicon Unified Memory (Stub)");
    return info;
}

double MacPlatform::processRssMiB() const
{
    // Future: mach_task_basic_info resident_size
    return 0.0;
}

bool MacPlatform::openExternalUrl(const QUrl& url) const
{
    return QDesktopServices::openUrl(url);
}

bool MacPlatform::isProcessRunning(const QString& pattern) const
{
    Q_UNUSED(pattern);
    return false;
}

} // namespace dfdx
