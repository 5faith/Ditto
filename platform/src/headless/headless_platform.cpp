#include "ditto/platform/headless_backend.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "../network_internal.h"

namespace ditto::platform::headless {
namespace {

std::string headlessRoot() {
    if (const char* env = std::getenv("DITTO_HEADLESS_DIR")) {
        if (*env) {
            return env;
        }
    }
#ifdef _WIN32
    auto pid = GetCurrentProcessId();
#else
    auto pid = getpid();
#endif
    return (std::filesystem::temp_directory_path() /
            ("ditto-headless-" + std::to_string(pid))).string();
}

class HeadlessPaths : public IPaths {
public:
    HeadlessPaths() {
        root_ = headlessRoot();
        try {
            std::filesystem::create_directories(root_ + "/data");
            std::filesystem::create_directories(root_ + "/config");
            std::filesystem::create_directories(root_ + "/cache");
        } catch (...) {
        }
    }
    std::string dataDir() const override { return root_ + "/data"; }
    std::string configDir() const override { return root_ + "/config"; }
    std::string cacheDir() const override { return root_ + "/cache"; }

private:
    std::string root_;
};

class HeadlessWindowTracker : public IWindowTracker {
public:
    WindowInfo foregroundWindow() const override {
        WindowInfo info;
        info.handle = 1;
        info.pid = 1;
        info.title = "Headless";
        info.appName = "ditto-headless";
        return info;
    }
    bool focusWindow(uint64_t) override { return true; }
};

class HeadlessAutoStart : public IAutoStart {
public:
    HeadlessAutoStart() {
        root_ = headlessRoot();
    }
    bool isEnabled() const override {
        return std::filesystem::exists(path());
    }
    bool setEnabled(bool enabled, const std::string& executablePath) override {
        try {
            std::filesystem::create_directories(root_ + "/config");
            if (enabled) {
                std::ofstream out(path(), std::ios::trunc);
                out << executablePath;
            } else {
                std::filesystem::remove(path());
            }
            return true;
        } catch (...) {
            return false;
        }
    }
    bool isSupported() const override { return true; }

private:
    std::string path() const { return root_ + "/config/autostart.enabled"; }
    std::string root_;
};

} // namespace

bool HeadlessClipboard::startMonitoring(std::function<void()> onChanged) {
    callback_ = std::move(onChanged);
    return true;
}

void HeadlessClipboard::stopMonitoring() {
    callback_ = nullptr;
}

core::FormatMap HeadlessClipboard::read() {
    return formats_;
}

bool HeadlessClipboard::write(const core::FormatMap& formats) {
    formats_ = formats;
    if (callback_) {
        callback_();
    }
    return true;
}

void HeadlessClipboard::inject(const core::FormatMap& formats) {
    formats_ = formats;
    if (callback_) {
        callback_();
    }
}

bool HeadlessHotkeyManager::registerHotkey(int id, const HotkeySpec& spec,
                                           std::function<void()> callback) {
    if (!spec.valid()) {
        return false;
    }
    entries_[id] = Entry{spec, std::move(callback)};
    return true;
}

void HeadlessHotkeyManager::unregisterHotkey(int id) {
    entries_.erase(id);
}

void HeadlessHotkeyManager::unregisterAll() {
    entries_.clear();
}

bool HeadlessHotkeyManager::isRegistered(int id) const {
    return entries_.find(id) != entries_.end();
}

HotkeySpec HeadlessHotkeyManager::registeredSpec(int id) const {
    auto it = entries_.find(id);
    return it == entries_.end() ? HotkeySpec{} : it->second.spec;
}

void HeadlessHotkeyManager::trigger(int id) {
    auto it = entries_.find(id);
    if (it != entries_.end() && it->second.callback) {
        it->second.callback();
    }
}

bool HeadlessPasteInjector::paste() {
    if (permission_ != PermissionState::Granted) {
        return false;
    }
    ++pasteCount_;
    return true;
}

PermissionState HeadlessPasteInjector::permissionState() const {
    return permission_;
}

bool HeadlessPasteInjector::requestPermission() {
    permission_ = PermissionState::Granted;
    return true;
}

bool HeadlessTrayIcon::show() {
    visible_ = true;
    return true;
}

void HeadlessTrayIcon::hide() {
    visible_ = false;
}

void HeadlessTrayIcon::setTooltip(const std::string& tooltip) {
    tooltip_ = tooltip;
}

void HeadlessTrayIcon::setMenu(const std::vector<TrayMenuItem>& items,
                               std::function<void(const std::string&)> onCommand) {
    items_ = items;
    onCommand_ = std::move(onCommand);
}

void HeadlessTrayIcon::invoke(const std::string& commandId) {
    if (onCommand_) {
        onCommand_(commandId);
    }
}

std::unique_ptr<PlatformBackend> createBackend() {
    auto backend = std::make_unique<PlatformBackend>();
    backend->name = "headless";
    backend->clipboard = std::make_unique<HeadlessClipboard>();
    backend->hotkeys = std::make_unique<HeadlessHotkeyManager>();
    backend->tray = std::make_unique<HeadlessTrayIcon>();
    backend->paste = std::make_unique<HeadlessPasteInjector>();
    backend->windowTracker = std::make_unique<HeadlessWindowTracker>();
    backend->paths = std::make_unique<HeadlessPaths>();
    backend->autostart = std::make_unique<HeadlessAutoStart>();
    backend->network = createTcpNetwork();
    backend->secretStore = createFileSecretStore(backend->paths->configDir() + "/secrets");
    return backend;
}

} // namespace ditto::platform::headless
