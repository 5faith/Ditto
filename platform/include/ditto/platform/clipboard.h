#pragma once

#include <functional>
#include <string>

#include "ditto/core/clip_format.h"

namespace ditto::platform {

class IClipboard {
public:
    virtual ~IClipboard() = default;

    // Starts monitoring the system clipboard. The callback is invoked whenever
    // the clipboard content changes (on a platform worker thread or the UI
    // thread depending on the backend).
    virtual bool startMonitoring(std::function<void()> onChanged) = 0;
    virtual void stopMonitoring() = 0;

    virtual core::FormatMap read() = 0;
    virtual bool write(const core::FormatMap& formats) = 0;

    virtual bool isSupported() const { return true; }
    // Human readable note about platform limitations (e.g. Wayland).
    virtual std::string capabilityNote() const { return {}; }
};

} // namespace ditto::platform
