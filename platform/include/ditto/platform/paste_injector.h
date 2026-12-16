#pragma once

#include <string>

namespace ditto::platform {

enum class PermissionState {
    Unknown,
    Granted,
    Denied,
    Unsupported,
};

class IPasteInjector {
public:
    virtual ~IPasteInjector() = default;

    // Simulates Ctrl+V / Cmd+V in the currently focused application.
    virtual bool paste() = 0;
    virtual PermissionState permissionState() const = 0;
    // Opens the platform permission guidance when needed.
    virtual bool requestPermission() = 0;
    virtual bool isSupported() const = 0;
    virtual std::string capabilityNote() const { return {}; }
};

} // namespace ditto::platform
