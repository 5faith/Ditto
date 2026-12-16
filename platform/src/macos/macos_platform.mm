#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>
#import <ApplicationServices/ApplicationServices.h>

#include "ditto/platform/platform.h"

#include <atomic>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../network_internal.h"

static std::string DittoFromNSString(NSString* value) {
    if (!value) return {};
    const char* utf8 = value.UTF8String;
    return utf8 ? std::string(utf8) : std::string();
}

namespace ditto::platform {
namespace {

std::string fromNSString(NSString* value) {
    return DittoFromNSString(value);
}

NSString* toNSString(const std::string& value) {
    return [NSString stringWithUTF8String:value.c_str()];
}

class MacClipboard : public IClipboard {
public:
    ~MacClipboard() override { stopMonitoring(); }

    bool startMonitoring(std::function<void()> onChanged) override {
        stopMonitoring();
        callback_ = std::move(onChanged);
        stop_ = false;
        lastChangeCount_ = [[NSPasteboard generalPasteboard] changeCount];
        thread_ = std::thread([this] {
            while (!stop_) {
                @autoreleasepool {
                    NSInteger count = [[NSPasteboard generalPasteboard] changeCount];
                    if (count != lastChangeCount_) {
                        lastChangeCount_ = count;
                        if (callback_) callback_();
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
        });
        return true;
    }

    void stopMonitoring() override {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
    }

    core::FormatMap read() override {
        @autoreleasepool {
            NSPasteboard* pb = [NSPasteboard generalPasteboard];
            core::ClipContent content;

            NSString* text = [pb stringForType:NSPasteboardTypeString];
            if (text) {
                content.text = fromNSString(text);
            }
            NSString* html = [pb stringForType:NSPasteboardTypeHTML];
            if (html) {
                content.html = fromNSString(html);
            }
            NSData* rtf = [pb dataForType:NSPasteboardTypeRTF];
            if (rtf) {
                content.rtf.assign(static_cast<const char*>(rtf.bytes),
                                   static_cast<const char*>(rtf.bytes) + rtf.length);
            }
            NSData* png = [pb dataForType:NSPasteboardTypePNG];
            if (png) {
                content.imageFormat = core::kFormatPng;
                content.imageData.assign(static_cast<const uint8_t*>(png.bytes),
                                         static_cast<const uint8_t*>(png.bytes) + png.length);
            }
            NSArray* urls = [pb readObjectsForClasses:@[[NSURL class]]
                                              options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
            if (urls) {
                for (NSURL* url in urls) {
                    if (url.fileURL) {
                        content.files.push_back(fromNSString(url.path));
                    }
                }
            }
            return core::contentToFormatMap(content);
        }
    }

    bool write(const core::FormatMap& formats) override {
        @autoreleasepool {
            core::ClipContent content = core::formatMapToContent(formats);
            NSPasteboard* pb = [NSPasteboard generalPasteboard];
            [pb clearContents];
            if (!content.files.empty()) {
                NSMutableArray* urls = [NSMutableArray array];
                for (const auto& file : content.files) {
                    [urls addObject:[NSURL fileURLWithPath:toNSString(file)]];
                }
                [pb writeObjects:urls];
            }
            if (!content.text.empty()) {
                [pb setString:toNSString(content.text) forType:NSPasteboardTypeString];
            }
            if (!content.html.empty()) {
                [pb setString:toNSString(content.html) forType:NSPasteboardTypeHTML];
            }
            if (!content.rtf.empty()) {
                NSData* data = [NSData dataWithBytes:content.rtf.data() length:content.rtf.size()];
                [pb setData:data forType:NSPasteboardTypeRTF];
            }
            if (!content.imageData.empty() &&
                (content.imageFormat == core::kFormatPng || content.imageFormat == "image/png")) {
                NSData* data = [NSData dataWithBytes:content.imageData.data()
                                              length:content.imageData.size()];
                [pb setData:data forType:NSPasteboardTypePNG];
            }
            return true;
        }
    }

private:
    std::function<void()> callback_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    NSInteger lastChangeCount_ = 0;
};

UInt32 macKeyCode(const std::string& key) {
    static const std::map<std::string, UInt32> table = {
        {"A", kVK_ANSI_A}, {"B", kVK_ANSI_B}, {"C", kVK_ANSI_C}, {"D", kVK_ANSI_D},
        {"E", kVK_ANSI_E}, {"F", kVK_ANSI_F}, {"G", kVK_ANSI_G}, {"H", kVK_ANSI_H},
        {"I", kVK_ANSI_I}, {"J", kVK_ANSI_J}, {"K", kVK_ANSI_K}, {"L", kVK_ANSI_L},
        {"M", kVK_ANSI_M}, {"N", kVK_ANSI_N}, {"O", kVK_ANSI_O}, {"P", kVK_ANSI_P},
        {"Q", kVK_ANSI_Q}, {"R", kVK_ANSI_R}, {"S", kVK_ANSI_S}, {"T", kVK_ANSI_T},
        {"U", kVK_ANSI_U}, {"V", kVK_ANSI_V}, {"W", kVK_ANSI_W}, {"X", kVK_ANSI_X},
        {"Y", kVK_ANSI_Y}, {"Z", kVK_ANSI_Z},
        {"0", kVK_ANSI_0}, {"1", kVK_ANSI_1}, {"2", kVK_ANSI_2}, {"3", kVK_ANSI_3},
        {"4", kVK_ANSI_4}, {"5", kVK_ANSI_5}, {"6", kVK_ANSI_6}, {"7", kVK_ANSI_7},
        {"8", kVK_ANSI_8}, {"9", kVK_ANSI_9},
        {"`", kVK_ANSI_Grave}, {"-", kVK_ANSI_Minus}, {"=", kVK_ANSI_Equal},
        {"[", kVK_ANSI_LeftBracket}, {"]", kVK_ANSI_RightBracket}, {"\\", kVK_ANSI_Backslash},
        {";", kVK_ANSI_Semicolon}, {"'", kVK_ANSI_Quote}, {",", kVK_ANSI_Comma},
        {".", kVK_ANSI_Period}, {"/", kVK_ANSI_Slash},
        {"Space", kVK_Space}, {"Enter", kVK_Return}, {"Escape", kVK_Escape}, {"Tab", kVK_Tab},
        {"F1", kVK_F1}, {"F2", kVK_F2}, {"F3", kVK_F3}, {"F4", kVK_F4},
        {"F5", kVK_F5}, {"F6", kVK_F6}, {"F7", kVK_F7}, {"F8", kVK_F8},
        {"F9", kVK_F9}, {"F10", kVK_F10}, {"F11", kVK_F11}, {"F12", kVK_F12},
    };
    std::string upper = key;
    for (char& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (upper.size() == 1 && upper[0] == '`') {
        return kVK_ANSI_Grave;
    }
    auto it = table.find(upper);
    if (it == table.end()) {
        it = table.find(key);
    }
    return it == table.end() ? 0 : it->second;
}

class MacHotkeyManager : public IHotkeyManager {
public:
    MacHotkeyManager() {
        EventTypeSpec eventType;
        eventType.eventClass = kEventClassKeyboard;
        eventType.eventKind = kEventHotKeyPressed;
        InstallApplicationEventHandler(&MacHotkeyManager::onHotkey, 1, &eventType, this, &handlerRef_);
    }

    ~MacHotkeyManager() override {
        unregisterAll();
        if (handlerRef_) {
            RemoveEventHandler(handlerRef_);
            handlerRef_ = nullptr;
        }
    }

    bool registerHotkey(int id, const HotkeySpec& spec, std::function<void()> callback) override {
        unregisterHotkey(id);
        UInt32 keyCode = macKeyCode(spec.key);
        if (keyCode == 0) return false;
        UInt32 modifiers = 0;
        if (spec.modifiers & kModCtrl) modifiers |= controlKey;
        if (spec.modifiers & kModAlt) modifiers |= optionKey;
        if (spec.modifiers & kModShift) modifiers |= shiftKey;
        if (spec.modifiers & kModMeta) modifiers |= cmdKey;

        EventHotKeyID hotKeyId{'DITT', static_cast<UInt32>(id)};
        EventHotKeyRef ref = nullptr;
        OSStatus status = RegisterEventHotKey(keyCode, modifiers, hotKeyId,
                                              GetApplicationEventTarget(), 0, &ref);
        if (status != noErr) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        entries_[id] = Entry{ref, std::move(callback)};
        return true;
    }

    void unregisterHotkey(int id) override {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(id);
        if (it != entries_.end()) {
            if (it->second.ref) UnregisterEventHotKey(it->second.ref);
            entries_.erase(it);
        }
    }

    void unregisterAll() override {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [id, entry] : entries_) {
            if (entry.ref) UnregisterEventHotKey(entry.ref);
        }
        entries_.clear();
    }

private:
    struct Entry {
        EventHotKeyRef ref = nullptr;
        std::function<void()> callback;
    };

    static OSStatus onHotkey(EventHandlerCallRef, EventRef event, void* userData) {
        auto* self = static_cast<MacHotkeyManager*>(userData);
        EventHotKeyID hotKeyId{};
        GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                          sizeof(hotKeyId), nullptr, &hotKeyId);
        std::function<void()> callback;
        {
            std::lock_guard<std::mutex> lock(self->mutex_);
            auto it = self->entries_.find(static_cast<int>(hotKeyId.id));
            if (it != self->entries_.end()) callback = it->second.callback;
        }
        if (callback) callback();
        return noErr;
    }

    EventHandlerRef handlerRef_ = nullptr;
    std::mutex mutex_;
    std::map<int, Entry> entries_;
};

} // namespace

@interface DittoTrayTarget : NSObject {
    std::function<void(const std::string&)> _callback;
}
- (instancetype)initWithCallback:(std::function<void(const std::string&)>)callback;
- (void)menuItemClicked:(NSMenuItem*)sender;
@end

@implementation DittoTrayTarget
- (instancetype)initWithCallback:(std::function<void(const std::string&)>)callback {
    if ((self = [super init])) {
        _callback = std::move(callback);
    }
    return self;
}
- (void)menuItemClicked:(NSMenuItem*)sender {
    if (_callback) {
        _callback(DittoFromNSString((NSString*)sender.representedObject));
    }
}
@end

namespace {

class MacTrayIcon : public ITrayIcon {
public:
    ~MacTrayIcon() override { hide(); }

    bool show() override {
        @autoreleasepool {
            if (!statusItem_) {
                NSStatusBar* bar = [NSStatusBar systemStatusBar];
                NSStatusItem* item = [bar statusItemWithLength:NSSquareStatusItemLength];
                item.button.title = @"D";
                statusItem_ = (__bridge_retained void*)item;
            }
            visible_ = true;
            return true;
        }
    }

    void hide() override {
        if (statusItem_) {
            @autoreleasepool {
                NSStatusItem* item = (__bridge_transfer NSStatusItem*)statusItem_;
                [[NSStatusBar systemStatusBar] removeStatusItem:item];
            }
            statusItem_ = nullptr;
        }
        visible_ = false;
    }

    void setTooltip(const std::string& tooltip) override {
        tooltip_ = tooltip;
        if (statusItem_) {
            @autoreleasepool {
                NSStatusItem* item = (__bridge NSStatusItem*)statusItem_;
                item.button.toolTip = toNSString(tooltip);
            }
        }
    }

    void setMenu(const std::vector<TrayMenuItem>& items,
                 std::function<void(const std::string&)> onCommand) override {
        @autoreleasepool {
            std::lock_guard<std::mutex> lock(mutex_);
            menuItems_ = items;
            onCommand_ = std::move(onCommand);
            if (target_) {
                CFRelease(target_);
                target_ = nullptr;
            }
            target_ = (__bridge_retained void*)[[DittoTrayTarget alloc]
                initWithCallback:[this](const std::string& id) { invoke(id); }];
            buildMenuLocked();
        }
    }

    bool visible() const { return visible_; }

private:
    void invoke(const std::string& id) {
        std::function<void(const std::string&)> callback;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callback = onCommand_;
        }
        if (callback) callback(id);
    }

    void buildMenuLocked() {
        if (!statusItem_ || !target_) return;
        NSStatusItem* item = (__bridge NSStatusItem*)statusItem_;
        NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Ditto"];
        DittoTrayTarget* target = (__bridge DittoTrayTarget*)target_;
        for (const auto& entry : menuItems_) {
            if (entry.separator) {
                [menu addItem:[NSMenuItem separatorItem]];
            } else {
                NSMenuItem* menuItem = [[NSMenuItem alloc]
                    initWithTitle:toNSString(entry.label)
                           action:@selector(menuItemClicked:)
                    keyEquivalent:@""];
                menuItem.target = target;
                menuItem.representedObject = toNSString(entry.id);
                [menu addItem:menuItem];
            }
        }
        item.menu = menu;
    }

    void* statusItem_ = nullptr;
    void* target_ = nullptr;
    bool visible_ = false;
    std::string tooltip_;
    std::mutex mutex_;
    std::vector<TrayMenuItem> menuItems_;
    std::function<void(const std::string&)> onCommand_;
};

class MacPasteInjector : public IPasteInjector {
public:
    bool paste() override {
        if (!AXIsProcessTrusted()) {
            return false;
        }
        CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
        CGEventRef down = CGEventCreateKeyboardEvent(source, (CGKeyCode)kVK_ANSI_V, true);
        CGEventRef up = CGEventCreateKeyboardEvent(source, (CGKeyCode)kVK_ANSI_V, false);
        CGEventSetFlags(down, kCGEventFlagMaskCommand);
        CGEventSetFlags(up, kCGEventFlagMaskCommand);
        CGEventPost(kCGHIDEventTap, down);
        CGEventPost(kCGHIDEventTap, up);
        CFRelease(down);
        CFRelease(up);
        if (source) CFRelease(source);
        return true;
    }

    PermissionState permissionState() const override {
        return AXIsProcessTrusted() ? PermissionState::Granted : PermissionState::Denied;
    }

    bool requestPermission() override {
        @autoreleasepool {
            NSDictionary* options = @{(__bridge NSString*)kAXTrustedCheckOptionPrompt: @YES};
            AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options);
            NSURL* url = [NSURL URLWithString:
                @"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"];
            [[NSWorkspace sharedWorkspace] openURL:url];
        }
        return AXIsProcessTrusted();
    }

    bool isSupported() const override { return true; }
};

class MacWindowTracker : public IWindowTracker {
public:
    WindowInfo foregroundWindow() const override {
        @autoreleasepool {
            WindowInfo info;
            NSRunningApplication* app = [[NSWorkspace sharedWorkspace] frontmostApplication];
            if (!app) return info;
            info.pid = app.processIdentifier;
            info.handle = info.pid;
            info.appName = fromNSString(app.localizedName);
            return info;
        }
    }

    bool focusWindow(uint64_t handle) override {
        @autoreleasepool {
            NSRunningApplication* app = [NSRunningApplication
                runningApplicationWithProcessIdentifier:static_cast<pid_t>(handle)];
            if (!app) return false;
            return [app activateWithOptions:NSApplicationActivateIgnoringOtherApps] == YES;
        }
    }
};

class MacPaths : public IPaths {
public:
    MacPaths() {
        @autoreleasepool {
            NSArray* support = NSSearchPathForDirectoriesInDomains(
                NSApplicationSupportDirectory, NSUserDomainMask, YES);
            NSArray* caches = NSSearchPathForDirectoriesInDomains(
                NSCachesDirectory, NSUserDomainMask, YES);
            dataDir_ = support.count ? fromNSString(support[0]) + "/Ditto" : ".";
            configDir_ = dataDir_;
            cacheDir_ = caches.count ? fromNSString(caches[0]) + "/Ditto" : ".";
            try {
                std::filesystem::create_directories(dataDir_);
                std::filesystem::create_directories(cacheDir_);
            } catch (...) {
            }
        }
    }

    std::string dataDir() const override { return dataDir_; }
    std::string configDir() const override { return configDir_; }
    std::string cacheDir() const override { return cacheDir_; }

private:
    std::string dataDir_;
    std::string configDir_;
    std::string cacheDir_;
};

class MacAutoStart : public IAutoStart {
public:
    MacAutoStart() {
        @autoreleasepool {
            NSString* homeDir = NSHomeDirectory();
            plistPath_ = fromNSString([homeDir stringByAppendingPathComponent:
                @"Library/LaunchAgents/com.ditto.app.plist"]);
        }
    }

    bool isEnabled() const override {
        return std::filesystem::exists(plistPath_);
    }

    bool setEnabled(bool enabled, const std::string& executablePath) override {
        try {
            if (!enabled) {
                std::filesystem::remove(plistPath_);
                return true;
            }
            std::filesystem::create_directories(std::filesystem::path(plistPath_).parent_path());
            std::ofstream out(plistPath_, std::ios::trunc);
            if (!out) return false;
            out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                   "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                << "<plist version=\"1.0\">\n<dict>\n"
                << "  <key>Label</key><string>com.ditto.app</string>\n"
                << "  <key>ProgramArguments</key><array><string>" << xmlEscape(executablePath)
                << "</string></array>\n"
                << "  <key>RunAtLoad</key><true/>\n"
                << "</dict>\n</plist>\n";
            return true;
        } catch (...) {
            return false;
        }
    }

private:
    static std::string xmlEscape(const std::string& value) {
        std::string out;
        for (char c : value) {
            if (c == '&') out += "&amp;";
            else if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else out.push_back(c);
        }
        return out;
    }
    std::string plistPath_;
};

} // namespace

std::unique_ptr<PlatformBackend> createMacBackend() {
    auto backend = std::make_unique<PlatformBackend>();
    backend->name = "macos";
    backend->clipboard = std::make_unique<MacClipboard>();
    backend->hotkeys = std::make_unique<MacHotkeyManager>();
    backend->tray = std::make_unique<MacTrayIcon>();
    backend->paste = std::make_unique<MacPasteInjector>();
    backend->windowTracker = std::make_unique<MacWindowTracker>();
    backend->paths = std::make_unique<MacPaths>();
    backend->autostart = std::make_unique<MacAutoStart>();
    backend->network = createTcpNetwork();
    backend->secretStore = createFileSecretStore(backend->paths->configDir() + "/secrets");
    return backend;
}

} // namespace ditto::platform

#endif
