#pragma once

#include <cstdint>
#include <string>

namespace ditto::platform {

struct WindowInfo {
    uint64_t handle = 0;
    uint64_t pid = 0;
    std::string title;
    std::string appName;
};

class IWindowTracker {
public:
    virtual ~IWindowTracker() = default;

    virtual WindowInfo foregroundWindow() const = 0;
    virtual bool focusWindow(uint64_t handle) = 0;
};

} // namespace ditto::platform
