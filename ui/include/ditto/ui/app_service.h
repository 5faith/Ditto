#pragma once

#include <QObject>
#include <QString>

#include <memory>
#include <string>
#include <vector>

#include "ditto/core/clip_repository.h"
#include "ditto/core/config.h"
#include "ditto/core/language.h"
#include "ditto/core/script.h"
#include "ditto/core/theme.h"
#include "ditto/platform/platform.h"
#include "ditto/platform/sync_service.h"

namespace ditto::ui {

class AppService : public QObject {
    Q_OBJECT
public:
    explicit AppService(std::unique_ptr<platform::PlatformBackend> backend, QObject* parent = nullptr);
    ~AppService() override;

    bool initialize(const std::string& resourceDir);
    void startMonitoring();

    core::ClipRepository& repository() { return repository_; }
    core::ConfigStore& config() { return config_; }
    core::LanguageCatalog& language() { return language_; }
    core::Theme& theme() { return theme_; }
    core::ScriptEngine& scriptEngine() { return script_; }
    platform::PlatformBackend& platform() { return *backend_; }
    const std::string& resourceDir() const { return resourceDir_; }

    std::vector<core::Clip> listClips(const std::string& query, core::SearchMode mode,
                                      int64_t parentId = -1, int copyBuffer = -1);
    std::vector<core::Clip> groups();
    bool assignClipToBuffer(int64_t clipId, int buffer);
    core::RepositoryStats stats();
    int importFromFile(const std::string& path);
    int exportToFile(const std::string& path);
    std::string databasePath() const;
    std::vector<std::string> availableThemes() const;
    std::vector<std::string> availableLanguages() const;
    std::string existingLanguageFile(const std::string& code) const;

    void captureCurrentClipboard();
    bool activateClip(int64_t clipId, bool autoPaste, bool plainTextOnly = false);
    bool copyClip(int64_t clipId, bool plainTextOnly = false);
    void deleteClip(int64_t clipId);
    void togglePin(int64_t clipId);
    void applyThemeFromConfig();
    void applyLanguageFromConfig();
    bool autoPasteEnabled() const;

    // Hotkey and LAN sync application after settings changed.
    void reloadHotkey();
    void reloadSyncServer();

signals:
    void clipsChanged();
    void statusMessage(const QString& message);
    void quickPasteRequested();
    void settingsRequested();
    void openRequested();
    void quitRequested();
    void hotkeyTriggered();

private:
    void handleClipboardChanged();
    void rememberPasteTarget();

    std::unique_ptr<platform::PlatformBackend> backend_;
    core::ClipRepository repository_;
    core::ConfigStore config_;
    core::LanguageCatalog language_;
    core::Theme theme_;
    core::ScriptEngine script_;
    std::string resourceDir_;
    std::unique_ptr<platform::SyncServer> syncServer_;
    uint64_t pasteTargetWindow_ = 0;
    bool suppressCapture_ = false;
};

} // namespace ditto::ui
