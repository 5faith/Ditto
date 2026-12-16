#pragma once

#include <memory>
#include <string>

#include "autostart.h"
#include "clipboard.h"
#include "hotkey.h"
#include "network.h"
#include "paste_injector.h"
#include "paths.h"
#include "secret_store.h"
#include "tray.h"
#include "window_tracker.h"

namespace ditto::platform {

struct PlatformBackend {
    std::string name;
    std::unique_ptr<IClipboard> clipboard;
    std::unique_ptr<IHotkeyManager> hotkeys;
    std::unique_ptr<ITrayIcon> tray;
    std::unique_ptr<IPasteInjector> paste;
    std::unique_ptr<IWindowTracker> windowTracker;
    std::unique_ptr<IPaths> paths;
    std::unique_ptr<IAutoStart> autostart;
    std::unique_ptr<INetwork> network;
    std::unique_ptr<ISecretStore> secretStore;
};

// force: empty = auto detect, or "headless" / "x11" / "win32" / "macos".
std::unique_ptr<PlatformBackend> createPlatformBackend(const std::string& force = {});

// Headless backend used by tests and CI without a desktop session.
namespace headless {
class HeadlessHotkeyManager;
std::unique_ptr<PlatformBackend> createBackend();
} // namespace headless

} // namespace ditto::platform
