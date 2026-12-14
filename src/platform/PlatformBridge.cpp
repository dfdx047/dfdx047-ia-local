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
