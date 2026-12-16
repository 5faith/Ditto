#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace ditto::platform {

enum HotkeyModifier : uint32_t {
    kModCtrl = 1u << 0,
    kModAlt = 1u << 1,
    kModShift = 1u << 2,
    kModMeta = 1u << 3, // Command on macOS, Super on Linux
};

struct HotkeySpec {
    uint32_t modifiers = 0;
    std::string key; // e.g. "`", "V", "F1", "Space", "Enter", "Escape", "Tab"

    bool valid() const { return !key.empty(); }
    std::string toString() const;
    static HotkeySpec fromString(const std::string& text);
    static HotkeySpec defaultQuickPaste();
};

class IHotkeyManager {
public:
    virtual ~IHotkeyManager() = default;

    virtual bool registerHotkey(int id, const HotkeySpec& spec, std::function<void()> callback) = 0;
    virtual void unregisterHotkey(int id) = 0;
    virtual void unregisterAll() = 0;
    virtual bool isSupported() const { return true; }
    virtual std::string capabilityNote() const { return {}; }
};

} // namespace ditto::platform
