#include "ditto/ui/application.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleHints>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QStatusBar>
#include <QSystemTrayIcon>

#include "ditto/platform/headless_backend.h"
#include "ditto/ui/app_service.h"
#include "ditto/ui/main_window.h"
#include "ditto/ui/quick_paste_dialog.h"
#include "ditto/ui/settings_dialog.h"

namespace ditto::ui {
namespace {

QIcon makeAppIcon() {
    QPixmap pixmap(32, 32);
    pixmap.fill(QColor(30, 116, 211));
    QPainter painter(&pixmap);
    painter.setPen(Qt::white);
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(22);
    painter.setFont(font);
    painter.drawText(pixmap.rect(), Qt::AlignCenter, QStringLiteral("D"));
    return QIcon(pixmap);
}

} // namespace

Application::Application(std::unique_ptr<platform::PlatformBackend> backend,
                         std::string resourceDir, QObject* parent)
    : QObject(parent), resourceDir_(std::move(resourceDir)),
      service_(std::make_unique<AppService>(std::move(backend))) {}

Application::~Application() = default;

bool Application::initialize() {
    if (!service_->initialize(resourceDir_)) {
        return false;
    }
    mainWindow_ = new MainWindow(*service_);
    quickPaste_ = new QuickPasteDialog(*service_, mainWindow_);

    connect(service_.get(), &AppService::clipsChanged, this, [this] {
        if (mainWindow_) mainWindow_->refresh();
        if (quickPaste_) quickPaste_->refresh();
    });
    connect(service_.get(), &AppService::statusMessage, this, &Application::onStatusMessage);
    connect(service_.get(), &AppService::openRequested, this, &Application::showMain);
    connect(service_.get(), &AppService::quickPasteRequested, this, &Application::showQuickPaste);
    connect(service_.get(), &AppService::settingsRequested, this, &Application::showSettings);
    connect(service_.get(), &AppService::quitRequested, qApp, [] { QCoreApplication::quit(); });
    connect(service_.get(), &AppService::hotkeyTriggered, this, &Application::showQuickPaste);
    connect(mainWindow_, &MainWindow::settingsRequested, this, &Application::showSettings);
    connect(quickPaste_, &QuickPasteDialog::clipActivated, this, &Application::onClipActivated);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this](Qt::ColorScheme) {
                if (service_->config().getString("Appearance", "Theme", "Classic") == "System") {
                    service_->applyThemeFromConfig();
                    mainWindow_->applyTheme();
                }
            });
#endif

    if (!service_->platform().tray->isSupported()) {
        setupFallbackTray();
    }

    service_->startMonitoring();
    mainWindow_->refresh();
    mainWindow_->show();
    return true;
}

void Application::setupFallbackTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    fallbackTray_ = new QSystemTrayIcon(makeAppIcon(), this);
    fallbackTray_->setToolTip(QStringLiteral("RDitto"));
    auto* menu = new QMenu();
    auto* openAction = menu->addAction(QStringLiteral("Open RDitto"));
    auto* quickAction = menu->addAction(QStringLiteral("Quick Paste"));
    auto* settingsAction = menu->addAction(QStringLiteral("Options"));
    menu->addSeparator();
    auto* quitAction = menu->addAction(QStringLiteral("Exit"));
    connect(openAction, &QAction::triggered, this, &Application::showMain);
    connect(quickAction, &QAction::triggered, this, &Application::showQuickPaste);
    connect(settingsAction, &QAction::triggered, this, &Application::showSettings);
    connect(quitAction, &QAction::triggered, qApp, [] { QCoreApplication::quit(); });
    fallbackTray_->setContextMenu(menu);
    connect(fallbackTray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showMain();
        }
    });
    fallbackTray_->show();
}

void Application::showMain() {
    mainWindow_->refresh();
    mainWindow_->show();
    mainWindow_->raise();
    mainWindow_->activateWindow();
}

void Application::showQuickPaste() {
    quickPaste_->showAndFocus();
}

void Application::showSettings() {
    if (!settings_) {
        settings_ = new SettingsDialog(*service_, mainWindow_);
        connect(settings_, &SettingsDialog::settingsSaved, this, &Application::applySettings);
    }
    settings_->loadFromConfig();
    settings_->show();
    settings_->raise();
    settings_->activateWindow();
}

void Application::applySettings() {
    service_->applyThemeFromConfig();
    service_->applyLanguageFromConfig();
    service_->reloadHotkey();
    service_->reloadSyncServer();
    mainWindow_->applyTheme();
    mainWindow_->retranslateUi();
    quickPaste_->retranslateUi();
    mainWindow_->refresh();
}

void Application::onClipActivated(qlonglong clipId) {
    service_->activateClip(clipId, service_->autoPasteEnabled());
}

void Application::onStatusMessage(const QString& message) {
    if (mainWindow_) {
        mainWindow_->statusBar()->showMessage(message, 6000);
    }
    if (fallbackTray_) {
        fallbackTray_->showMessage(QStringLiteral("RDitto"), message, QSystemTrayIcon::Information, 4000);
    }
}

} // namespace ditto::ui
