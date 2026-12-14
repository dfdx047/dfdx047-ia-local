#pragma once

#include "platform/PlatformBridge.h"

namespace dfdx {

class LinuxPlatform final : public PlatformBridge {
public:
    QString platformName() const override;
    QString defaultBaseDir() const override;
    QString defaultDataDir() const override;
    SystemMemoryInfo systemMemoryInfo() const override;
    GpuVramInfo gpuVramInfo() const override;
    double processRssMiB() const override;
    bool openExternalUrl(const QUrl& url) const override;
    bool isProcessRunning(const QString& pattern) const override;
};

} // namespace dfdx
