#pragma once

#include <QObject>

#include <memory>
#include <string>

#include "ditto/platform/platform.h"

class QSystemTrayIcon;

namespace ditto::ui {

class AppService;
class MainWindow;
class QuickPasteDialog;
class SettingsDialog;

class Application : public QObject {
    Q_OBJECT
public:
    Application(std::unique_ptr<platform::PlatformBackend> backend,
                std::string resourceDir, QObject* parent = nullptr);
    ~Application() override;

    bool initialize();

private slots:
    void showMain();
    void showQuickPaste();
    void showSettings();
    void applySettings();
    void onClipActivated(qlonglong clipId);
    void onStatusMessage(const QString& message);

private:
    void setupFallbackTray();

    std::string resourceDir_;
    std::unique_ptr<AppService> service_;
    MainWindow* mainWindow_ = nullptr;
    QuickPasteDialog* quickPaste_ = nullptr;
    SettingsDialog* settings_ = nullptr;
    QSystemTrayIcon* fallbackTray_ = nullptr;
};

} // namespace ditto::ui
