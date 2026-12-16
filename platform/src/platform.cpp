#include "ditto/platform/platform.h"

#include <cstdlib>

#include "ditto/platform/headless_backend.h"
#include "network_internal.h"

namespace ditto::platform {

std::unique_ptr<PlatformBackend> createPlatformBackend(const std::string& force) {
    if (force == "headless") {
        return headless::createBackend();
    }
    if (const char* env = std::getenv("DITTO_PLATFORM")) {
        if (std::string(env) == "headless") {
            return headless::createBackend();
        }
    }
#if defined(_WIN32)
    if (force.empty() || force == "win32") {
        return createWindowsBackend();
    }
#elif defined(__APPLE__)
    if (force.empty() || force == "macos") {
        return createMacBackend();
    }
#elif defined(DITTO_HAVE_X11)
    if (force == "x11" || (force.empty() && std::getenv("DISPLAY") != nullptr)) {
        return createX11Backend();
    }
#else
    (void)force;
#endif
    return headless::createBackend();
}

} // namespace ditto::platform
