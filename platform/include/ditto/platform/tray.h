#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ditto::platform {

struct TrayMenuItem {
    std::string id;
    std::string label;
    bool separator = false;

    static TrayMenuItem sep() { return TrayMenuItem{"", "", true}; }
};

class ITrayIcon {
public:
    virtual ~ITrayIcon() = default;

    virtual bool show() = 0;
    virtual void hide() = 0;
    virtual void setTooltip(const std::string& tooltip) = 0;
    virtual void setMenu(const std::vector<TrayMenuItem>& items,
                         std::function<void(const std::string&)> onCommand) = 0;
    virtual bool isSupported() const { return true; }
    virtual std::string capabilityNote() const { return {}; }
};

} // namespace ditto::platform
