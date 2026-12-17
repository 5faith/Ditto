#ifdef _WIN32

#include "ditto/platform/platform.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <condition_variable>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../network_internal.h"

namespace ditto::platform {
namespace {

std::wstring toWide(const std::string& text) {
    if (text.empty()) return {};
    int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(size > 0 ? size - 1 : 0), L'\0');
    if (size > 1) {
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
    }
    return out;
}

std::string toUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                   nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                        out.data(), size, nullptr, nullptr);
    return out;
}

std::string formatNameFromId(UINT format) {
    switch (format) {
        case CF_UNICODETEXT: return core::kFormatUnicodeText;
        case CF_TEXT: return core::kFormatText;
        case CF_DIB: return core::kFormatDib;
        case CF_HDROP: return core::kFormatHdrop;
        default: break;
    }
    wchar_t name[256];
    int len = GetClipboardFormatNameW(format, name, 256);
    if (len > 0) {
        return toUtf8(std::wstring(name, static_cast<size_t>(len)));
    }
    return {};
}

UINT formatIdFromName(const std::string& name) {
    if (name == core::kFormatUnicodeText) return CF_UNICODETEXT;
    if (name == core::kFormatText) return CF_TEXT;
    if (name == core::kFormatDib) return CF_DIB;
    if (name == core::kFormatHdrop) return CF_HDROP;
    return RegisterClipboardFormatW(toWide(name).c_str());
}

class WindowsClipboard : public IClipboard {
public:
    ~WindowsClipboard() override { stopMonitoring(); }

    bool startMonitoring(std::function<void()> onChanged) override {
        stopMonitoring();
        callback_ = std::move(onChanged);
        ready_ = false;
        thread_ = std::thread([this] { monitorLoop(); });
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return ready_; });
        return hwnd_ != nullptr;
    }

    void stopMonitoring() override {
        if (thread_.joinable()) {
            if (hwnd_) {
                PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            }
            thread_.join();
        }
        hwnd_ = nullptr;
    }

    core::FormatMap read() override {
        core::FormatMap result;
        if (!OpenClipboard(nullptr)) {
            return result;
        }
        UINT format = 0;
        while ((format = EnumClipboardFormats(format)) != 0) {
            std::string name = formatNameFromId(format);
            if (name.empty()) continue;
            HANDLE handle = GetClipboardData(format);
            if (!handle) continue;
            SIZE_T size = GlobalSize(handle);
            if (size == 0) continue;
            void* data = GlobalLock(handle);
            if (!data) continue;
            std::vector<uint8_t> bytes(static_cast<const uint8_t*>(data),
                                       static_cast<const uint8_t*>(data) + size);
            GlobalUnlock(handle);
            result[name] = std::move(bytes);
        }
        CloseClipboard();
        return result;
    }

    bool write(const core::FormatMap& formats) override {
        if (formats.empty()) return false;
        if (!OpenClipboard(nullptr)) return false;
        if (!EmptyClipboard()) {
            CloseClipboard();
            return false;
        }
        for (const auto& [name, data] : formats) {
            UINT format = formatIdFromName(name);
            if (format == 0) continue;
            std::vector<uint8_t> bytes = data;
            if (name == core::kFormatUnicodeText || name == core::kFormatText ||
                name == core::kFormatHdrop) {
                if (bytes.size() < 2 || bytes[bytes.size() - 1] != 0 || bytes[bytes.size() - 2] != 0) {
                    bytes.push_back(0);
                    bytes.push_back(0);
                }
            }
            HGLOBAL global = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
            if (!global) continue;
            void* target = GlobalLock(global);
            if (target) {
                memcpy(target, bytes.data(), bytes.size());
                GlobalUnlock(global);
                SetClipboardData(format, global);
            } else {
                GlobalFree(global);
            }
        }
        CloseClipboard();
        return true;
    }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_CLIPBOARDUPDATE) {
            auto* self = reinterpret_cast<WindowsClipboard*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (self && self->callback_) {
                self->callback_();
            }
            return 0;
        }
        if (msg == WM_CLOSE) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (msg == WM_DESTROY) {
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void monitorLoop() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &WindowsClipboard::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"DittoClipboardMonitorWindow";
        RegisterClassExW(&wc);
        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0,
                                    HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
        if (hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
            AddClipboardFormatListener(hwnd);
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            hwnd_ = hwnd;
            ready_ = true;
        }
        cv_.notify_all();
        if (!hwnd) return;
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        RemoveClipboardFormatListener(hwnd);
    }

    std::function<void()> callback_;
    std::thread thread_;
    HWND hwnd_ = nullptr;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool ready_ = false;
};

UINT keyToVk(const std::string& key) {
    if (key.size() > 1) {
        if (key[0] == 'F' && key.size() <= 3) {
            int n = std::atoi(key.c_str() + 1);
            if (n >= 1 && n <= 12) return VK_F1 + static_cast<UINT>(n - 1);
        }
        if (key == "Space") return VK_SPACE;
        if (key == "Enter") return VK_RETURN;
        if (key == "Escape") return VK_ESCAPE;
        if (key == "Tab") return VK_TAB;
    }
    wchar_t ch = static_cast<wchar_t>(toWide(key).at(0));
    SHORT scan = VkKeyScanW(ch);
    if (scan == -1) return 0;
    return static_cast<UINT>(scan & 0xFF);
}

class WindowsHotkeyManager : public IHotkeyManager {
public:
    WindowsHotkeyManager() {
        thread_ = std::thread([this] { run(); });
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return hwnd_ != nullptr; });
    }

    ~WindowsHotkeyManager() override {
        if (thread_.joinable()) {
            if (hwnd_) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            thread_.join();
        }
    }

    bool registerHotkey(int id, const HotkeySpec& spec, std::function<void()> callback) override {
        if (!hwnd_ || !spec.valid()) return false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callbacks_[id] = std::move(callback);
            specs_[id] = spec;
        }
        return SendMessageW(hwnd_, WM_APP + 1, static_cast<WPARAM>(id), 0) != 0;
    }

    void unregisterHotkey(int id) override {
        if (hwnd_) {
            SendMessageW(hwnd_, WM_APP + 2, static_cast<WPARAM>(id), 0);
        }
        std::lock_guard<std::mutex> lock(mutex_);
        callbacks_.erase(id);
        specs_.erase(id);
    }

    void unregisterAll() override {
        if (hwnd_) {
            SendMessageW(hwnd_, WM_APP + 3, 0, 0);
        }
        std::lock_guard<std::mutex> lock(mutex_);
        callbacks_.clear();
        specs_.clear();
    }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<WindowsHotkeyManager*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) {
            if (msg == WM_HOTKEY) {
                std::function<void()> callback;
                {
                    std::lock_guard<std::mutex> lock(self->mutex_);
                    auto it = self->callbacks_.find(static_cast<int>(wParam));
                    if (it != self->callbacks_.end()) callback = it->second;
                }
                if (callback) callback();
                return 0;
            }
            if (msg == WM_APP + 1) {
                int id = static_cast<int>(wParam);
                HotkeySpec spec;
                {
                    std::lock_guard<std::mutex> lock(self->mutex_);
                    auto it = self->specs_.find(id);
                    if (it != self->specs_.end()) spec = it->second;
                }
                UINT vk = keyToVk(spec.key);
                UINT mods = 0;
                if (spec.modifiers & kModCtrl) mods |= MOD_CONTROL;
                if (spec.modifiers & kModAlt) mods |= MOD_ALT;
                if (spec.modifiers & kModShift) mods |= MOD_SHIFT;
                if (spec.modifiers & kModMeta) mods |= MOD_WIN;
                BOOL ok = vk ? RegisterHotKey(hwnd, id, mods | MOD_NOREPEAT, vk) : FALSE;
                return ok ? 1 : 0;
            }
            if (msg == WM_APP + 2) {
                UnregisterHotKey(hwnd, static_cast<int>(wParam));
                return 0;
            }
            if (msg == WM_APP + 3) {
                for (auto& [id, spec] : self->specs_) {
                    UnregisterHotKey(hwnd, id);
                }
                return 0;
            }
            if (msg == WM_CLOSE) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (msg == WM_DESTROY) {
                PostQuitMessage(0);
                return 0;
            }
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void run() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &WindowsHotkeyManager::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"DittoHotkeyWindow";
        RegisterClassExW(&wc);
        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0,
                                    HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
        if (hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            hwnd_ = hwnd;
        }
        cv_.notify_all();
        if (!hwnd) return;
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    std::thread thread_;
    HWND hwnd_ = nullptr;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::map<int, std::function<void()>> callbacks_;
    std::map<int, HotkeySpec> specs_;
};

class WindowsTrayIcon : public ITrayIcon {
public:
    ~WindowsTrayIcon() override { hide(); }

    bool show() override {
        visible_ = true;
        return updateIcon(true);
    }

    void hide() override {
        visible_ = false;
        updateIcon(false);
    }

    void setTooltip(const std::string& tooltip) override {
        tooltip_ = tooltip;
        if (visible_) updateIcon(true);
    }

    void setMenu(const std::vector<TrayMenuItem>& items,
                 std::function<void(const std::string&)> onCommand) override {
        std::lock_guard<std::mutex> lock(mutex_);
        menuItems_ = items;
        onCommand_ = std::move(onCommand);
    }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<WindowsTrayIcon*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self && msg == WM_APP + 10) {
            if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                self->showMenu(hwnd);
            } else if (lParam == WM_LBUTTONDBLCLK) {
                self->invoke("open");
            }
            return 0;
        }
        if (msg == WM_COMMAND && self) {
            UINT id = LOWORD(wParam);
            self->invokeById(hwnd, id);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void ensureWindow() {
        if (hwnd_) return;
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &WindowsTrayIcon::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"DittoTrayWindow";
        RegisterClassExW(&wc);
        hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
        if (hwnd_) {
            SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        }
    }

    bool updateIcon(bool add) {
        ensureWindow();
        if (!hwnd_) return false;
        NOTIFYICONDATAW data{};
        data.cbSize = sizeof(data);
        data.hWnd = hwnd_;
        data.uID = 1;
        data.uFlags = NIF_MESSAGE | NIF_TIP | NIF_ICON;
        data.uCallbackMessage = WM_APP + 10;
        data.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        std::wstring tip = toWide(tooltip_.empty() ? "RDitto" : tooltip_);
        wcsncpy(data.szTip, tip.c_str(), tip.size() < 127 ? tip.size() : 127);
        return Shell_NotifyIconW(add ? NIM_ADD : NIM_DELETE, &data) != FALSE;
    }

    void showMenu(HWND hwnd) {
        std::vector<TrayMenuItem> items;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            items = menuItems_;
        }
        HMENU menu = CreatePopupMenu();
        std::map<UINT, std::string> commandById;
        UINT command = 1000;
        for (const auto& item : items) {
            if (item.separator) {
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            } else {
                AppendMenuW(menu, MF_STRING, command, toWide(item.label).c_str());
                commandById[command] = item.id;
                ++command;
            }
        }
        SetForegroundWindow(hwnd);
        UINT selected = static_cast<UINT>(TrackPopupMenu(
            menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, 0, 0, 0, hwnd, nullptr));
        DestroyMenu(menu);
        if (selected != 0) {
            auto it = commandById.find(selected);
            if (it != commandById.end()) {
                invoke(it->second);
            }
        }
    }

    void invokeById(HWND, UINT id) {
        std::vector<TrayMenuItem> items;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            items = menuItems_;
        }
        int index = 0;
        int current = 1000;
        for (const auto& item : items) {
            if (item.separator) continue;
            if (static_cast<UINT>(current) == id) {
                invoke(item.id);
                return;
            }
            ++current;
            ++index;
        }
    }

    void invoke(const std::string& id) {
        std::function<void(const std::string&)> callback;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callback = onCommand_;
        }
        if (callback) callback(id);
    }

    HWND hwnd_ = nullptr;
    bool visible_ = false;
    std::string tooltip_;
    std::mutex mutex_;
    std::vector<TrayMenuItem> menuItems_;
    std::function<void(const std::string&)> onCommand_;
};

class WindowsPasteInjector : public IPasteInjector {
public:
    bool paste() override {
        INPUT inputs[4]{};
        inputs[0].type = INPUT_KEYBOARD;
        inputs[0].ki.wVk = VK_CONTROL;
        inputs[1].type = INPUT_KEYBOARD;
        inputs[1].ki.wVk = 'V';
        inputs[2].type = INPUT_KEYBOARD;
        inputs[2].ki.wVk = 'V';
        inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
        inputs[3].type = INPUT_KEYBOARD;
        inputs[3].ki.wVk = VK_CONTROL;
        inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
        return SendInput(4, inputs, sizeof(INPUT)) == 4;
    }

    PermissionState permissionState() const override { return PermissionState::Granted; }
    bool requestPermission() override { return true; }
    bool isSupported() const override { return true; }
};

class WindowsWindowTracker : public IWindowTracker {
public:
    WindowInfo foregroundWindow() const override {
        WindowInfo info;
        HWND hwnd = GetForegroundWindow();
        if (!hwnd) return info;
        info.handle = reinterpret_cast<uint64_t>(hwnd);
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        info.pid = pid;
        wchar_t title[512];
        int len = GetWindowTextW(hwnd, title, 512);
        if (len > 0) info.title = toUtf8(std::wstring(title, static_cast<size_t>(len)));
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (process) {
            wchar_t path[MAX_PATH];
            DWORD size = MAX_PATH;
            if (QueryFullProcessImageNameW(process, 0, path, &size)) {
                std::filesystem::path p(path);
                info.appName = toUtf8(p.filename().wstring());
            }
            CloseHandle(process);
        }
        return info;
    }

    bool focusWindow(uint64_t handle) override {
        return SetForegroundWindow(reinterpret_cast<HWND>(handle)) != FALSE;
    }
};

class WindowsPaths : public IPaths {
public:
    WindowsPaths() {
        dataDir_ = knownFolder(FOLDERID_RoamingAppData) + L"\\Ditto";
        configDir_ = dataDir_;
        cacheDir_ = knownFolder(FOLDERID_LocalAppData) + L"\\Ditto";
        try {
            std::filesystem::create_directories(dataDir_);
            std::filesystem::create_directories(cacheDir_);
        } catch (...) {
        }
    }

    std::string dataDir() const override { return toUtf8(dataDir_); }
    std::string configDir() const override { return toUtf8(configDir_); }
    std::string cacheDir() const override { return toUtf8(cacheDir_); }

private:
    std::wstring knownFolder(REFKNOWNFOLDERID id) const {
        PWSTR path = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)) && path) {
            std::wstring result(path);
            CoTaskMemFree(path);
            return result;
        }
        return L".";
    }
    std::wstring dataDir_;
    std::wstring configDir_;
    std::wstring cacheDir_;
};

class WindowsAutoStart : public IAutoStart {
public:
    bool isEnabled() const override {
        wchar_t value[1024];
        DWORD size = sizeof(value);
        HKEY key;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
            return false;
        }
        bool exists = RegQueryValueExW(key, L"Ditto", nullptr, nullptr,
                                       reinterpret_cast<LPBYTE>(value), &size) == ERROR_SUCCESS;
        RegCloseKey(key);
        return exists;
    }

    bool setEnabled(bool enabled, const std::string& executablePath) override {
        HKEY key;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0,
                            KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
            return false;
        }
        bool ok = false;
        if (enabled) {
            std::wstring quoted = L"\"" + toWide(executablePath) + L"\"";
            ok = RegSetValueExW(key, L"Ditto", 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(quoted.c_str()),
                                static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        } else {
            LONG result = RegDeleteValueW(key, L"Ditto");
            ok = result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
        }
        RegCloseKey(key);
        return ok;
    }

private:
    static constexpr const wchar_t* kRunKey =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
};

} // namespace

std::unique_ptr<PlatformBackend> createWindowsBackend() {
    auto backend = std::make_unique<PlatformBackend>();
    backend->name = "win32";
    backend->clipboard = std::make_unique<WindowsClipboard>();
    backend->hotkeys = std::make_unique<WindowsHotkeyManager>();
    backend->tray = std::make_unique<WindowsTrayIcon>();
    backend->paste = std::make_unique<WindowsPasteInjector>();
    backend->windowTracker = std::make_unique<WindowsWindowTracker>();
    backend->paths = std::make_unique<WindowsPaths>();
    backend->autostart = std::make_unique<WindowsAutoStart>();
    backend->network = createTcpNetwork();
    backend->secretStore = createFileSecretStore(backend->paths->configDir() + "\\secrets");
    return backend;
}

} // namespace ditto::platform

#endif
