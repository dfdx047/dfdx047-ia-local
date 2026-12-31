// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <cstdint>
#include <memory>

namespace dfdx {

struct SystemMemoryInfo {
    uint64_t totalMiB = 0;
    uint64_t availableMiB = 0;
    uint64_t usedMiB = 0;
};

struct GpuVramInfo {
    bool available = false;
    QString name;
    uint64_t usedMiB = 0;
    uint64_t freeMiB = 0;
    uint64_t totalMiB = 0;
};

/**
 * @brief Cross-platform OS abstraction for telemetry, paths, and desktop actions.
 * Linux (CachyOS/Wayland) is fully implemented; macOS has a compilable stub for future Apple Silicon support.
 */
class PlatformBridge {
public:
    virtual ~PlatformBridge() = default;

    virtual QString platformName() const = 0;
    virtual QString defaultBaseDir() const = 0;
    virtual QString defaultDataDir() const = 0;
    virtual SystemMemoryInfo systemMemoryInfo() const = 0;
    virtual GpuVramInfo gpuVramInfo() const = 0;
    virtual double processRssMiB() const = 0;
    virtual bool openExternalUrl(const QUrl& url) const = 0;
    virtual bool isProcessRunning(const QString& pattern) const = 0;

    static std::unique_ptr<PlatformBridge> create();
};

} // namespace dfdx
