#include "ditto/ui/app_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMetaObject>
#include <QStyleHints>
#include <QTimer>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "ditto/core/capture_filter.h"
#include "ditto/core/error.h"

namespace ditto::ui {
namespace {

std::vector<std::string> listFiles(const std::string& dir, const std::string& extension) {
    std::vector<std::string> result;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() == extension) {
            result.push_back(entry.path().stem().string());
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

} // namespace

AppService::AppService(std::unique_ptr<platform::PlatformBackend> backend, QObject* parent)
    : QObject(parent), backend_(std::move(backend)) {}

AppService::~AppService() {
    if (syncServer_) {
        syncServer_->stop();
        syncServer_.reset();
    }
    if (backend_) {
        backend_->clipboard->stopMonitoring();
        backend_->hotkeys->unregisterAll();
        if (backend_->tray) backend_->tray->hide();
    }
}

bool AppService::initialize(const std::string& resourceDir) {
    resourceDir_ = resourceDir;
    config_.load(backend_->paths->settingsPath());

    std::string dbPath = config_.getString("General", "DBPath");
    if (dbPath.empty()) {
        dbPath = backend_->paths->databasePath();
    }
    repository_.open(dbPath);

    applyThemeFromConfig();
    applyLanguageFromConfig();

    // Tray integration through the platform abstraction.
    auto& tray = *backend_->tray;
    if (tray.isSupported()) {
        std::vector<platform::TrayMenuItem> items = {
            {"open", language_.translate("Ditto")},
            {"quickpaste", language_.translate("Quick Paste")},
            {"settings", language_.translate("Options")},
            platform::TrayMenuItem::sep(),
            {"quit", language_.translate("Exit")},
        };
        tray.setMenu(items, [this](const std::string& id) {
            QMetaObject::invokeMethod(this, [this, id] {
                if (id == "open") {
                    emit openRequested();
                } else if (id == "quickpaste") {
                    emit quickPasteRequested();
                } else if (id == "settings") {
                    emit settingsRequested();
                } else if (id == "quit") {
                    emit quitRequested();
                }
            }, Qt::QueuedConnection);
        });
        tray.setTooltip("Ditto");
        if (!tray.show()) {
            emit statusMessage(QStringLiteral("Tray icon unavailable: ") +
                               QString::fromStdString(tray.capabilityNote()));
        }
    }
    reloadHotkey();
    reloadSyncServer();
    return true;
}

void AppService::startMonitoring() {
    auto& clipboard = *backend_->clipboard;
    if (!clipboard.startMonitoring([this] { handleClipboardChanged(); })) {
        emit statusMessage(QStringLiteral("Clipboard monitoring unavailable: ") +
                           QString::fromStdString(clipboard.capabilityNote()));
    } else if (!clipboard.capabilityNote().empty()) {
        emit statusMessage(QString::fromStdString(clipboard.capabilityNote()));
    }
}

void AppService::handleClipboardChanged() {
    QMetaObject::invokeMethod(this, [this] { captureCurrentClipboard(); }, Qt::QueuedConnection);
}

void AppService::rememberPasteTarget() {
    if (!backend_ || !backend_->windowTracker) return;
    platform::WindowInfo info = backend_->windowTracker->foregroundWindow();
    if (info.handle == 0) return;
    if (info.pid == static_cast<uint64_t>(QCoreApplication::applicationPid())) return;
    pasteTargetWindow_ = info.handle;
}

void AppService::captureCurrentClipboard() {
    if (suppressCapture_) return;
    rememberPasteTarget();
    try {
        auto formats = backend_->clipboard->read();
        if (formats.empty()) return;

        auto filterOptions = core::CaptureFilterOptions::fromConfigStrings(
            config_.getString("Capture", "IgnoredFormats"),
            config_.getString("Capture", "IgnoredApps"),
            config_.getInt("Capture", "MaxBytes", 0));
        std::string sourceApp = backend_->windowTracker->foregroundWindow().appName;
        formats = core::applyCaptureFilter(formats, sourceApp, filterOptions);
        if (formats.empty()) return;

        auto content = core::formatMapToContent(formats);
        if (content.empty()) return;

        if (config_.getBool("Scripts", "Enabled", false) && !content.text.empty()) {
            std::string script = config_.getString("Scripts", "OnCopy");
            if (!script.empty()) {
                content.text = script_.transform(script, content.text);
                formats = core::contentToFormatMap(content);
            }
        }

        repository_.addContent(formats, 0, true);
        repository_.prune(config_.getInt("General", "MaxClips", 0),
                          config_.getInt("General", "MaxTotalBytes", 0));
        emit clipsChanged();
    } catch (const std::exception& e) {
        emit statusMessage(QString::fromStdString(e.what()));
    }
}

bool AppService::activateClip(int64_t clipId, bool autoPaste, bool plainTextOnly) {
    if (!copyClip(clipId, plainTextOnly)) return false;
    repository_.markPasted(clipId);
    emit clipsChanged();
    if (autoPaste && autoPasteEnabled() && backend_->paste->isSupported()) {
        if (backend_->paste->permissionState() != platform::PermissionState::Granted) {
            backend_->paste->requestPermission();
            emit statusMessage(QString::fromStdString(backend_->paste->capabilityNote()));
            return true;
        }
        auto* paste = backend_->paste.get();
        QTimer::singleShot(120, this, [this, paste] {
            if (pasteTargetWindow_ != 0) {
                backend_->windowTracker->focusWindow(pasteTargetWindow_);
            }
            QTimer::singleShot(40, this, [paste] { paste->paste(); });
        });
    }
    return true;
}

bool AppService::copyClip(int64_t clipId, bool plainTextOnly) {
    auto clip = repository_.clipById(clipId);
    if (!clip) return false;
    core::FormatMap formats;
    if (plainTextOnly) {
        core::ClipContent content;
        content.text = clip->text;
        formats = core::contentToFormatMap(content);
    } else {
        for (const auto& format : clip->formats) {
            formats[format.name] = format.data;
        }
        if (formats.empty() && !clip->text.empty()) {
            core::ClipContent content;
            content.text = clip->text;
            formats = core::contentToFormatMap(content);
        }
    }
    suppressCapture_ = true;
    bool ok = backend_->clipboard->write(formats);
    // Reset suppression after the clipboard change notification has been handled.
    QTimer::singleShot(300, this, [this] { suppressCapture_ = false; });
    return ok;
}

void AppService::deleteClip(int64_t clipId) {
    repository_.deleteClipWithData(clipId);
    emit clipsChanged();
}

void AppService::togglePin(int64_t clipId) {
    auto clip = repository_.clipById(clipId);
    if (!clip) return;
    repository_.setPinned(clipId, !clip->pinned());
    emit clipsChanged();
}

std::vector<core::Clip> AppService::listClips(const std::string& query, core::SearchMode mode,
                                              int64_t parentId, int copyBuffer) {
    core::SearchOptions options;
    options.query = query;
    options.mode = mode;
    try {
        if (copyBuffer >= 0) {
            auto clips = repository_.clipsInCopyBuffer(copyBuffer);
            return core::filterClips(clips, options);
        }
        core::ClipFilter filter;
        filter.parentId = parentId;
        filter.includeGroups = false;
        return repository_.search(options, filter);
    } catch (const std::exception& e) {
        emit statusMessage(QString::fromStdString(e.what()));
        return {};
    }
}

bool AppService::assignClipToBuffer(int64_t clipId, int buffer) {
    if (clipId <= 0 || buffer <= 0) return false;
    return repository_.assignCopyBuffer(buffer, clipId);
}

core::RepositoryStats AppService::stats() {
    return repository_.stats();
}

int AppService::importFromFile(const std::string& path) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            emit statusMessage(QStringLiteral("Failed to open import file"));
            return -1;
        }
        std::string xml((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        int imported = repository_.importXml(xml);
        emit clipsChanged();
        return imported;
    } catch (const std::exception& e) {
        emit statusMessage(QString::fromStdString(e.what()));
        return -1;
    }
}

int AppService::exportToFile(const std::string& path) {
    try {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            emit statusMessage(QStringLiteral("Failed to open export file"));
            return -1;
        }
        std::string xml = repository_.exportXml();
        out.write(xml.data(), static_cast<std::streamsize>(xml.size()));
        return repository_.countClips(false);
    } catch (const std::exception& e) {
        emit statusMessage(QString::fromStdString(e.what()));
        return -1;
    }
}

std::string AppService::databasePath() const {
    return repository_.path();
}

std::vector<core::Clip> AppService::groups() {
    core::ClipFilter filter;
    filter.parentId = -1;
    filter.includeGroups = true;
    auto all = repository_.clips(filter);
    std::vector<core::Clip> result;
    for (const auto& clip : all) {
        if (clip.isGroup) result.push_back(clip);
    }
    return result;
}

std::vector<std::string> AppService::availableThemes() const {
    return listFiles(resourceDir_ + "/Themes", ".xml");
}

std::vector<std::string> AppService::availableLanguages() const {
    return listFiles(resourceDir_ + "/Language", ".xml");
}

std::string AppService::existingLanguageFile(const std::string& code) const {
    return resourceDir_ + "/Language/" + code + ".xml";
}

void AppService::applyThemeFromConfig() {
    std::string themeName = config_.getString("Appearance", "Theme", "Classic");
    if (themeName == "System") {
        bool dark = false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#endif
        theme_ = dark ? core::Theme::dark() : core::Theme::classic();
        return;
    }
    std::string path = resourceDir_ + "/Themes/" + themeName + ".xml";
    try {
        theme_ = core::Theme::loadFromFile(path);
    } catch (...) {
        theme_ = themeName == "Dark" ? core::Theme::dark() : core::Theme::classic();
    }
}

void AppService::applyLanguageFromConfig() {
    std::string code = config_.getString("Appearance", "Language", "English");
    if (!language_.loadFromFile(existingLanguageFile(code))) {
        language_.loadFromFile(existingLanguageFile("English"));
    }
}

bool AppService::autoPasteEnabled() const {
    return config_.getBool("QuickPaste", "AutoPaste", true);
}

void AppService::reloadHotkey() {
    auto& hotkeys = *backend_->hotkeys;
    hotkeys.unregisterAll();
    if (!hotkeys.isSupported()) {
        emit statusMessage(QStringLiteral("Hotkeys unavailable: ") +
                           QString::fromStdString(hotkeys.capabilityNote()));
        return;
    }
    std::string text = config_.getString("QuickPaste", "Hotkey", "Ctrl+`");
    auto spec = platform::HotkeySpec::fromString(text);
    if (!spec.valid()) {
        spec = platform::HotkeySpec::defaultQuickPaste();
    }
    bool ok = hotkeys.registerHotkey(1, spec, [this] {
        QMetaObject::invokeMethod(this, [this] {
            rememberPasteTarget();
            emit hotkeyTriggered();
        }, Qt::QueuedConnection);
    });
    if (!ok) {
        emit statusMessage(QString::fromStdString(hotkeys.capabilityNote()));
    }
}

void AppService::reloadSyncServer() {
    if (syncServer_) {
        syncServer_->stop();
        syncServer_.reset();
    }
    if (!config_.getBool("Sync", "Enabled", false)) {
        return;
    }
    int port = config_.getInt("Sync", "Port", 8848);
    if (port <= 0 || port > 65535) {
        port = 8848;
    }
    platform::SyncHandlers handlers;
    handlers.onClip = [this](const std::string& text) {
        QMetaObject::invokeMethod(this, [this, text] {
            try {
                core::ClipContent content;
                content.text = text;
                repository_.addContent(core::contentToFormatMap(content), 0, true);
                emit clipsChanged();
                emit statusMessage(QStringLiteral("Received clipboard from LAN peer"));
            } catch (const std::exception& e) {
                emit statusMessage(QString::fromStdString(e.what()));
            }
        }, Qt::QueuedConnection);
    };
    handlers.onFile = [this](const std::string& name, const std::vector<uint8_t>& data) {
        QMetaObject::invokeMethod(this, [this, name, data] {
            try {
                auto dir = std::filesystem::path(backend_->paths->dataDir()) / "Received";
                std::filesystem::create_directories(dir);
                std::string safeName = std::filesystem::path(name).filename().string();
                if (safeName.empty() || safeName == "." || safeName == "..") {
                    safeName = "received.bin";
                }
                auto target = dir / safeName;
                std::ofstream out(target, std::ios::binary | std::ios::trunc);
                out.write(reinterpret_cast<const char*>(data.data()),
                          static_cast<std::streamsize>(data.size()));
                emit statusMessage(QString::fromStdString("Received file: " + target.string()));
            } catch (const std::exception& e) {
                emit statusMessage(QString::fromStdString(e.what()));
            }
        }, Qt::QueuedConnection);
    };
    syncServer_ = std::make_unique<platform::SyncServer>(*backend_->network,
                                                         static_cast<uint16_t>(port),
                                                         std::move(handlers));
    if (!syncServer_->start()) {
        syncServer_.reset();
        emit statusMessage(QStringLiteral("LAN sync could not listen on port ") + QString::number(port));
    }
}

} // namespace ditto::ui
