// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "platform/PlatformBridge.h"

#ifdef __APPLE__
#include "platform/MacPlatform.h"
#else
#include "platform/LinuxPlatform.h"
#endif

namespace dfdx {

std::unique_ptr<PlatformBridge> PlatformBridge::create()
{
#ifdef __APPLE__
    return std::make_unique<MacPlatform>();
#else
    return std::make_unique<LinuxPlatform>();
#endif
}

} // namespace dfdx
