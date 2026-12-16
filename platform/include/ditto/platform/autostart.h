#pragma once

#include <string>

namespace ditto::platform {

class IAutoStart {
public:
    virtual ~IAutoStart() = default;

    virtual bool isEnabled() const = 0;
    virtual bool setEnabled(bool enabled, const std::string& executablePath) = 0;
    virtual bool isSupported() const { return true; }
    virtual std::string capabilityNote() const { return {}; }
};

} // namespace ditto::platform
