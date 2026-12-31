// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "platform/PlatformBridge.h"

namespace dfdx {

/**
 * @brief Compilable macOS platform stub prepared for future Apple Silicon integration:
 *  - Metal RHI backend (default on macOS Qt Quick)
 *  - Unified Memory telemetry via sysctl("hw.memsize") & host_statistics64(vm_stat)
 *  - CoreAudio input capture via Qt Multimedia
 *  - Remote Basalt-Ada connection over SSH tunnel or LAN
 */
class MacPlatform final : public PlatformBridge {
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
