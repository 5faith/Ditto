#if defined(DITTO_HAVE_X11)

#include "ditto/platform/platform.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xfixes.h>
#include <X11/keysym.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "../network_internal.h"

namespace ditto::platform {
namespace {

const char* kClipboardAtomName = "CLIPBOARD";

std::string getEnv(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

bool isWaylandSession() {
    return !getEnv("WAYLAND_DISPLAY").empty();
}

class X11Clipboard : public IClipboard {
public:
    ~X11Clipboard() override {
        stopMonitoring();
        stopOwner();
    }

    bool isSupported() const override {
        return !getEnv("DISPLAY").empty();
    }

    std::string capabilityNote() const override {
        if (!isSupported()) return "X11 display is not available";
        if (isWaylandSession()) {
            return "Running under Wayland: clipboard integration is limited to XWayland apps";
        }
        return {};
    }

    bool startMonitoring(std::function<void()> onChanged) override {
        stopMonitoring();
        if (!isSupported()) return false;
        callback_ = std::move(onChanged);
        stop_ = false;
        thread_ = std::thread([this] { monitorLoop(); });
        return true;
    }

    void stopMonitoring() override {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
    }

    core::FormatMap read() override {
        core::FormatMap result;
        if (!isSupported()) return result;
        Display* display = XOpenDisplay(nullptr);
        if (!display) return result;

        Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
        Atom clipboard = XInternAtom(display, kClipboardAtomName, False);
        Atom property = XInternAtom(display, "DITTO_SELECTION", False);
        if (XGetSelectionOwner(display, clipboard) == None) {
            XDestroyWindow(display, window);
            XCloseDisplay(display);
            return result;
        }

        auto requestTarget = [&](Atom target, std::vector<unsigned char>& out) -> bool {
            out.clear();
            XDeleteProperty(display, window, property);
            XConvertSelection(display, clipboard, target, property, window, CurrentTime);
            XFlush(display);
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
            while (std::chrono::steady_clock::now() < deadline) {
                while (XPending(display)) {
                    XEvent event;
                    XNextEvent(display, &event);
                    if (event.type != SelectionNotify) continue;
                    if (event.xselection.requestor != window) continue;
                    if (event.xselection.property == None) return false;
                    Atom type = 0;
                    int format = 0;
                    unsigned long items = 0;
                    unsigned long remaining = 0;
                    unsigned char* data = nullptr;
                    int rc = XGetWindowProperty(display, window, property, 0, 16 * 1024 * 1024,
                                                False, AnyPropertyType, &type, &format,
                                                &items, &remaining, &data);
                    if (rc != Success || !data) return false;
                    size_t unit = format == 8 ? 1 : (format == 16 ? 2 : sizeof(unsigned long));
                    out.assign(data, data + items * unit);
                    XFree(data);
                    XDeleteProperty(display, window, property);
                    return true;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return false;
        };

        // Negotiate the advertised targets first. Some selection owners (for
        // example xclip) return their payload even for unsupported targets,
        // which would otherwise duplicate text/image data under wrong formats.
        bool hasTargets = false;
        std::vector<Atom> supportedTargets;
        {
            std::vector<unsigned char> targetsData;
            Atom targetsAtom = XInternAtom(display, "TARGETS", False);
            if (requestTarget(targetsAtom, targetsData)) {
                hasTargets = true;
                const size_t count = targetsData.size() / sizeof(unsigned long);
                const auto* atoms = reinterpret_cast<const unsigned long*>(targetsData.data());
                for (size_t i = 0; i < count; ++i) {
                    supportedTargets.push_back(static_cast<Atom>(atoms[i]));
                }
            }
        }
        auto hasTarget = [&](const char* name) {
            if (!hasTargets) return true;
            Atom atom = XInternAtom(display, name, False);
            return std::find(supportedTargets.begin(), supportedTargets.end(), atom) !=
                   supportedTargets.end();
        };
        auto readTarget = [&](const char* targetName) -> std::vector<uint8_t> {
            if (!hasTarget(targetName)) return {};
            std::vector<unsigned char> raw;
            if (!requestTarget(XInternAtom(display, targetName, False), raw)) return {};
            return std::vector<uint8_t>(raw.begin(), raw.end());
        };

        core::ClipContent content;
        auto text = readTarget("UTF8_STRING");
        if (text.empty()) text = readTarget("text/plain;charset=utf-8");
        if (text.empty()) text = readTarget("text/plain");
        if (!text.empty()) {
            content.text.assign(reinterpret_cast<const char*>(text.data()), text.size());
        }
        auto html = readTarget("text/html");
        if (!html.empty()) {
            content.html.assign(reinterpret_cast<const char*>(html.data()), html.size());
        }
        auto rtf = readTarget("text/rtf");
        if (!rtf.empty()) {
            content.rtf.assign(reinterpret_cast<const char*>(rtf.data()), rtf.size());
        }
        auto png = readTarget("image/png");
        if (!png.empty()) {
            content.imageFormat = core::kFormatPng;
            content.imageData = std::move(png);
        }
        auto uris = readTarget("text/uri-list");
        if (!uris.empty()) {
            std::string list(reinterpret_cast<const char*>(uris.data()), uris.size());
            std::istringstream in(list);
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.rfind("file://", 0) == 0) {
                    content.files.push_back(line.substr(7));
                }
            }
        }
        XDestroyWindow(display, window);
        XCloseDisplay(display);
        result = core::contentToFormatMap(content);
        return result;
    }

    bool write(const core::FormatMap& formats) override {
        if (!isSupported() || formats.empty()) return false;
        stopOwner();
        core::ClipContent content = core::formatMapToContent(formats);
        std::map<std::string, std::vector<uint8_t>> targets;
        if (!content.text.empty()) {
            std::vector<uint8_t> bytes(content.text.begin(), content.text.end());
            targets["UTF8_STRING"] = bytes;
            targets["text/plain;charset=utf-8"] = bytes;
            targets["text/plain"] = bytes;
        }
        if (!content.html.empty()) {
            targets["text/html"] = std::vector<uint8_t>(content.html.begin(), content.html.end());
        }
        if (!content.rtf.empty()) {
            targets["text/rtf"] = std::vector<uint8_t>(content.rtf.begin(), content.rtf.end());
        }
        if (!content.imageData.empty()) {
            targets[content.imageFormat == core::kFormatPng ? "image/png" : "image/png"] =
                content.imageData;
        }
        if (!content.files.empty()) {
            std::string list;
            for (const auto& file : content.files) {
                list += "file://" + file + "\r\n";
            }
            targets["text/uri-list"] = std::vector<uint8_t>(list.begin(), list.end());
        }
        ownerTargets_ = std::move(targets);
        ownerStop_ = false;
        ownerThread_ = std::thread([this] { ownerLoop(); });
        return true;
    }

private:
    void monitorLoop() {
        Display* display = XOpenDisplay(nullptr);
        if (!display) return;
        int eventBase = 0;
        int errorBase = 0;
        if (!XFixesQueryExtension(display, &eventBase, &errorBase)) {
            XCloseDisplay(display);
            return;
        }
        Window root = DefaultRootWindow(display);
        Atom clipboard = XInternAtom(display, kClipboardAtomName, False);
        XFixesSelectSelectionInput(display, root, clipboard, XFixesSetSelectionOwnerNotifyMask);
        XFlush(display);
        while (!stop_) {
            while (XPending(display)) {
                XEvent event;
                XNextEvent(display, &event);
                if (event.type == eventBase + XFixesSelectionNotify) {
                    auto* notify = reinterpret_cast<XFixesSelectionNotifyEvent*>(&event);
                    if (notify->selection == clipboard && callback_) {
                        callback_();
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        XCloseDisplay(display);
    }

    void stopOwner() {
        ownerStop_ = true;
        if (ownerThread_.joinable()) ownerThread_.join();
    }

    void ownerLoop() {
        Display* display = XOpenDisplay(nullptr);
        if (!display) return;
        Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
        Atom clipboard = XInternAtom(display, kClipboardAtomName, False);
        Atom targetsAtom = XInternAtom(display, "TARGETS", False);
        Atom property = XInternAtom(display, "DITTO_RESPONSE", False);

        std::map<Atom, std::vector<uint8_t>> atomData;
        for (const auto& [name, bytes] : ownerTargets_) {
            atomData[XInternAtom(display, name.c_str(), False)] = bytes;
        }
        std::vector<Atom> targetList;
        targetList.push_back(targetsAtom);
        for (const auto& [atom, bytes] : atomData) {
            targetList.push_back(atom);
        }

        XSetSelectionOwner(display, clipboard, window, CurrentTime);
        XFlush(display);
        while (!ownerStop_) {
            while (XPending(display)) {
                XEvent event;
                XNextEvent(display, &event);
                if (event.type == SelectionRequest) {
                    auto& request = event.xselectionrequest;
                    XEvent response{};
                    response.xselection.type = SelectionNotify;
                    response.xselection.requestor = request.requestor;
                    response.xselection.selection = request.selection;
                    response.xselection.target = request.target;
                    response.xselection.property = request.property;
                    response.xselection.time = request.time;
                    if (request.target == targetsAtom) {
                        XChangeProperty(display, request.requestor, request.property,
                                        XA_ATOM, 32, PropModeReplace,
                                        reinterpret_cast<unsigned char*>(targetList.data()),
                                        static_cast<int>(targetList.size()));
                    } else {
                        auto it = atomData.find(request.target);
                        if (it == atomData.end()) {
                            response.xselection.property = None;
                        } else {
                            XChangeProperty(display, request.requestor, request.property,
                                            request.target, 8, PropModeReplace,
                                            it->second.data(),
                                            static_cast<int>(it->second.size()));
                        }
                    }
                    XSendEvent(display, request.requestor, False, 0, &response);
                    XFlush(display);
                } else if (event.type == SelectionClear) {
                    ownerStop_ = true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        XDestroyWindow(display, window);
        XCloseDisplay(display);
    }

    std::function<void()> callback_;
    std::thread thread_;
    std::atomic<bool> stop_{false};

    std::map<std::string, std::vector<uint8_t>> ownerTargets_;
    std::thread ownerThread_;
    std::atomic<bool> ownerStop_{true};
};

KeySym keySymFor(const std::string& key) {
    if (key.size() == 1) {
        char c = key[0];
        if (c == '`') return XK_grave;
        std::string upper(1, static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        return XStringToKeysym(upper.c_str());
    }
    if (key == "Space") return XK_space;
    if (key == "Enter") return XK_Return;
    if (key == "Escape") return XK_Escape;
    if (key == "Tab") return XK_Tab;
    return XStringToKeysym(key.c_str());
}

class X11HotkeyManager : public IHotkeyManager {
public:
    X11HotkeyManager() {
        if (pipe(pipeFd_) != 0) {
            return;
        }
        thread_ = std::thread([this] { run(); });
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return ready_; });
    }

    ~X11HotkeyManager() override {
        stop_ = true;
        if (pipeFd_[1] >= 0) {
            char c = 1;
            ssize_t unused = write(pipeFd_[1], &c, 1);
            (void)unused;
        }
        if (thread_.joinable()) thread_.join();
        if (pipeFd_[0] >= 0) close(pipeFd_[0]);
        if (pipeFd_[1] >= 0) close(pipeFd_[1]);
    }

    bool isSupported() const override { return !getEnv("DISPLAY").empty(); }
    std::string capabilityNote() const override {
        return isWaylandSession() ? "Wayland restricts global hotkeys" : std::string();
    }

    bool registerHotkey(int id, const HotkeySpec& spec, std::function<void()> callback) override {
        if (!isSupported() || !spec.valid()) return false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_.push_back(Pending{id, spec, std::move(callback)});
        }
        if (pipeFd_[1] >= 0) {
            char c = 1;
            ssize_t unused = write(pipeFd_[1], &c, 1);
            (void)unused;
        }
        return true;
    }

    void unregisterHotkey(int id) override {
        std::lock_guard<std::mutex> lock(mutex_);
        remove_.push_back(id);
        if (pipeFd_[1] >= 0) {
            char c = 1;
            ssize_t unused = write(pipeFd_[1], &c, 1);
            (void)unused;
        }
    }

    void unregisterAll() override {
        std::lock_guard<std::mutex> lock(mutex_);
        remove_.push_back(-1);
        if (pipeFd_[1] >= 0) {
            char c = 1;
            ssize_t unused = write(pipeFd_[1], &c, 1);
            (void)unused;
        }
    }

private:
    struct Pending {
        int id;
        HotkeySpec spec;
        std::function<void()> callback;
    };
    struct Entry {
        KeyCode keyCode = 0;
        unsigned int modifiers = 0;
        std::function<void()> callback;
    };

    void run() {
        Display* display = XOpenDisplay(nullptr);
        if (!display) {
            std::lock_guard<std::mutex> lock(mutex_);
            ready_ = true;
            cv_.notify_all();
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ready_ = true;
        }
        cv_.notify_all();
        Window root = DefaultRootWindow(display);
        while (!stop_) {
            while (XPending(display)) {
                XEvent event;
                XNextEvent(display, &event);
                if (event.type == KeyPress) {
                    std::function<void()> callback;
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        for (auto& [id, entry] : entries_) {
                            unsigned int state = event.xkey.state &
                                (ControlMask | Mod1Mask | ShiftMask | Mod4Mask);
                            if (entry.keyCode == event.xkey.keycode && entry.modifiers == state) {
                                callback = entry.callback;
                                break;
                            }
                        }
                    }
                    if (callback) callback();
                }
            }
            processPending(display, root);

            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(pipeFd_[0], &fds);
            int xfd = ConnectionNumber(display);
            FD_SET(xfd, &fds);
            int maxFd = std::max(pipeFd_[0], xfd);
            timeval timeout{0, 50000};
            select(maxFd + 1, &fds, nullptr, nullptr, &timeout);
            if (FD_ISSET(pipeFd_[0], &fds)) {
                char buffer[256];
                ssize_t unused = read(pipeFd_[0], buffer, sizeof(buffer));
                (void)unused;
            }
        }
        for (auto& [id, entry] : entries_) {
            XUngrabKey(display, entry.keyCode, entry.modifiers, root);
            XUngrabKey(display, entry.keyCode, entry.modifiers | LockMask, root);
            XUngrabKey(display, entry.keyCode, entry.modifiers | Mod2Mask, root);
        }
        XCloseDisplay(display);
    }

    void processPending(Display* display, Window root) {
        std::vector<Pending> pending;
        std::vector<int> removals;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending.swap(pending_);
            removals.swap(remove_);
        }
        for (int id : removals) {
            auto ungrab = [&](int targetId) {
                auto it = entries_.find(targetId);
                if (it == entries_.end()) return;
                XUngrabKey(display, it->second.keyCode, it->second.modifiers, root);
                XUngrabKey(display, it->second.keyCode, it->second.modifiers | LockMask, root);
                XUngrabKey(display, it->second.keyCode, it->second.modifiers | Mod2Mask, root);
                entries_.erase(it);
            };
            if (id == -1) {
                for (auto& [key, entry] : entries_) {
                    XUngrabKey(display, entry.keyCode, entry.modifiers, root);
                    XUngrabKey(display, entry.keyCode, entry.modifiers | LockMask, root);
                    XUngrabKey(display, entry.keyCode, entry.modifiers | Mod2Mask, root);
                }
                entries_.clear();
            } else {
                ungrab(id);
            }
        }
        for (auto& item : pending) {
            KeySym sym = keySymFor(item.spec.key);
            if (sym == NoSymbol) continue;
            KeyCode keyCode = XKeysymToKeycode(display, sym);
            if (keyCode == 0) continue;
            unsigned int modifiers = 0;
            if (item.spec.modifiers & kModCtrl) modifiers |= ControlMask;
            if (item.spec.modifiers & kModAlt) modifiers |= Mod1Mask;
            if (item.spec.modifiers & kModShift) modifiers |= ShiftMask;
            if (item.spec.modifiers & kModMeta) modifiers |= Mod4Mask;
            XGrabKey(display, keyCode, modifiers, root, True, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, keyCode, modifiers | LockMask, root, True, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, keyCode, modifiers | Mod2Mask, root, True, GrabModeAsync, GrabModeAsync);
            entries_[item.id] = Entry{keyCode, modifiers, std::move(item.callback)};
        }
        XFlush(display);
    }

    int pipeFd_[2]{-1, -1};
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool ready_ = false;
    std::atomic<bool> stop_{false};
    std::map<int, Entry> entries_;
    std::vector<Pending> pending_;
    std::vector<int> remove_;
};

class X11TrayIcon : public ITrayIcon {
public:
    bool show() override { return false; }
    void hide() override {}
    void setTooltip(const std::string&) override {}
    void setMenu(const std::vector<TrayMenuItem>&,
                 std::function<void(const std::string&)>) override {}
    bool isSupported() const override { return false; }
    std::string capabilityNote() const override {
        return "Linux tray requires StatusNotifierItem/AppIndicator support";
    }
};

class X11PasteInjector : public IPasteInjector {
public:
    bool paste() override {
        if (!isSupported()) return false;
        Display* display = XOpenDisplay(nullptr);
        if (!display) return false;
        KeyCode ctrl = XKeysymToKeycode(display, XK_Control_L);
        KeyCode v = XKeysymToKeycode(display, XStringToKeysym("v"));
        XTestFakeKeyEvent(display, ctrl, True, CurrentTime);
        XTestFakeKeyEvent(display, v, True, CurrentTime);
        XTestFakeKeyEvent(display, v, False, CurrentTime);
        XTestFakeKeyEvent(display, ctrl, False, CurrentTime);
        XFlush(display);
        XCloseDisplay(display);
        return true;
    }

    PermissionState permissionState() const override {
        return isSupported() ? PermissionState::Granted : PermissionState::Unsupported;
    }
    bool requestPermission() override { return isSupported(); }
    bool isSupported() const override { return !getEnv("DISPLAY").empty(); }
    std::string capabilityNote() const override {
        return isWaylandSession() ? "Wayland restricts input injection; clips are copied to clipboard only"
                                  : std::string();
    }
};

class X11WindowTracker : public IWindowTracker {
public:
    WindowInfo foregroundWindow() const override {
        WindowInfo info;
        Display* display = XOpenDisplay(nullptr);
        if (!display) return info;
        Window root = DefaultRootWindow(display);
        Atom activeAtom = XInternAtom(display, "_NET_ACTIVE_WINDOW", False);
        Atom actualType = 0;
        int actualFormat = 0;
        unsigned long items = 0, remaining = 0;
        unsigned char* data = nullptr;
        Window active = None;
        if (XGetWindowProperty(display, root, activeAtom, 0, 1, False, XA_WINDOW, &actualType,
                               &actualFormat, &items, &remaining, &data) == Success && data) {
            active = *reinterpret_cast<Window*>(data);
            XFree(data);
        }
        if (active == None) {
            // No EWMH window manager (e.g. Xvfb): fall back to the X input focus.
            Window focus = None;
            int revertTo = RevertToNone;
            XGetInputFocus(display, &focus, &revertTo);
            if (focus != None && focus != PointerRoot) {
                active = focus;
            }
        }
        if (active != None) {
            info.handle = active;
            Atom pidAtom = XInternAtom(display, "_NET_WM_PID", False);
            unsigned char* pidData = nullptr;
            if (XGetWindowProperty(display, active, pidAtom, 0, 1, False, XA_CARDINAL,
                                   &actualType, &actualFormat, &items, &remaining, &pidData) == Success &&
                pidData) {
                info.pid = *reinterpret_cast<unsigned long*>(pidData);
                XFree(pidData);
                if (info.pid > 0) {
                    std::ifstream comm("/proc/" + std::to_string(info.pid) + "/comm");
                    std::getline(comm, info.appName);
                }
            }
            Atom nameAtom = XInternAtom(display, "_NET_WM_NAME", False);
            Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
            unsigned char* nameData = nullptr;
            if (XGetWindowProperty(display, active, nameAtom, 0, 1024, False, utf8, &actualType,
                                   &actualFormat, &items, &remaining, &nameData) == Success && nameData) {
                info.title.assign(reinterpret_cast<const char*>(nameData), items);
                XFree(nameData);
            }
        }
        XCloseDisplay(display);
        return info;
    }

    bool focusWindow(uint64_t handle) override {
        Display* display = XOpenDisplay(nullptr);
        if (!display) return false;
        Window window = static_cast<Window>(handle);
        XMapRaised(display, window);
        XSetInputFocus(display, window, RevertToParent, CurrentTime);
        XFlush(display);
        XCloseDisplay(display);
        return true;
    }
};

class X11Paths : public IPaths {
public:
    X11Paths() {
        std::string home = getEnv("HOME");
        std::string dataHome = getEnv("XDG_DATA_HOME");
        std::string configHome = getEnv("XDG_CONFIG_HOME");
        std::string cacheHome = getEnv("XDG_CACHE_HOME");
        if (dataHome.empty()) dataHome = home + "/.local/share";
        if (configHome.empty()) configHome = home + "/.config";
        if (cacheHome.empty()) cacheHome = home + "/.cache";
        dataDir_ = dataHome + "/Ditto";
        configDir_ = configHome + "/Ditto";
        cacheDir_ = cacheHome + "/Ditto";
        try {
            std::filesystem::create_directories(dataDir_);
            std::filesystem::create_directories(configDir_);
            std::filesystem::create_directories(cacheDir_);
        } catch (...) {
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

class X11AutoStart : public IAutoStart {
public:
    X11AutoStart() {
        std::string configHome = getEnv("XDG_CONFIG_HOME");
        if (configHome.empty()) configHome = getEnv("HOME") + "/.config";
        desktopPath_ = configHome + "/autostart/ditto.desktop";
    }

    bool isEnabled() const override {
        return std::filesystem::exists(desktopPath_);
    }

    bool setEnabled(bool enabled, const std::string& executablePath) override {
        try {
            if (!enabled) {
                std::filesystem::remove(desktopPath_);
                return true;
            }
            std::filesystem::create_directories(std::filesystem::path(desktopPath_).parent_path());
            std::ofstream out(desktopPath_, std::ios::trunc);
            if (!out) return false;
            out << "[Desktop Entry]\n"
                << "Type=Application\n"
                << "Name=Ditto\n"
                << "Exec=\"" << executablePath << "\"\n"
                << "X-GNOME-Autostart-enabled=true\n";
            return true;
        } catch (...) {
            return false;
        }
    }

private:
    std::string desktopPath_;
};

} // namespace

std::unique_ptr<PlatformBackend> createX11Backend() {
    auto backend = std::make_unique<PlatformBackend>();
    backend->name = "x11";
    backend->clipboard = std::make_unique<X11Clipboard>();
    backend->hotkeys = std::make_unique<X11HotkeyManager>();
    backend->tray = std::make_unique<X11TrayIcon>();
    backend->paste = std::make_unique<X11PasteInjector>();
    backend->windowTracker = std::make_unique<X11WindowTracker>();
    backend->paths = std::make_unique<X11Paths>();
    backend->autostart = std::make_unique<X11AutoStart>();
    backend->network = createTcpNetwork();
    backend->secretStore = createFileSecretStore(backend->paths->configDir() + "/secrets");
    return backend;
}

} // namespace ditto::platform

#endif
