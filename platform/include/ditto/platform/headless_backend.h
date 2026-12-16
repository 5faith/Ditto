#pragma once

#include <functional>
#include <map>
#include <string>

#include "platform.h"

namespace ditto::platform::headless {

class HeadlessClipboard : public IClipboard {
public:
    bool startMonitoring(std::function<void()> onChanged) override;
    void stopMonitoring() override;
    core::FormatMap read() override;
    bool write(const core::FormatMap& formats) override;

    // Test helper: simulate an external clipboard change and fire the callback.
    void inject(const core::FormatMap& formats);

private:
    core::FormatMap formats_;
    std::function<void()> callback_;
};

class HeadlessHotkeyManager : public IHotkeyManager {
public:
    bool registerHotkey(int id, const HotkeySpec& spec, std::function<void()> callback) override;
    void unregisterHotkey(int id) override;
    void unregisterAll() override;

    bool isRegistered(int id) const;
    void trigger(int id);
    HotkeySpec registeredSpec(int id) const;

private:
    struct Entry {
        HotkeySpec spec;
        std::function<void()> callback;
    };
    std::map<int, Entry> entries_;
};

class HeadlessPasteInjector : public IPasteInjector {
public:
    bool paste() override;
    PermissionState permissionState() const override;
    bool requestPermission() override;
    bool isSupported() const override { return true; }

    int pasteCount() const { return pasteCount_; }
    void setPermissionState(PermissionState state) { permission_ = state; }

private:
    PermissionState permission_ = PermissionState::Granted;
    int pasteCount_ = 0;
};

class HeadlessTrayIcon : public ITrayIcon {
public:
    bool show() override;
    void hide() override;
    void setTooltip(const std::string& tooltip) override;
    void setMenu(const std::vector<TrayMenuItem>& items,
                 std::function<void(const std::string&)> onCommand) override;

    bool visible() const { return visible_; }
    const std::string& tooltip() const { return tooltip_; }
    void invoke(const std::string& commandId);

private:
    bool visible_ = false;
    std::string tooltip_;
    std::vector<TrayMenuItem> items_;
    std::function<void(const std::string&)> onCommand_;
};

std::unique_ptr<PlatformBackend> createBackend();

} // namespace ditto::platform::headless
