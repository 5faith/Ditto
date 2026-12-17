#include "ditto/ui/settings_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include "ditto/ui/app_service.h"

namespace ditto::ui {

SettingsDialog::SettingsDialog(AppService& service, QWidget* parent)
    : QDialog(parent), service_(service) {
    setWindowTitle(QStringLiteral("RDitto Options"));
    resize(480, 360);

    auto* layout = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);

    // General tab.
    auto* general = new QWidget(this);
    auto* generalForm = new QFormLayout(general);
    autoStart_ = new QCheckBox(QStringLiteral("Start RDitto on login"), general);
    autoPaste_ = new QCheckBox(QStringLiteral("Paste automatically after selection"), general);
    maxClips_ = new QSpinBox(general);
    maxClips_->setRange(0, 100000);
    maxClips_->setSpecialValueText(QStringLiteral("Unlimited"));
    maxTotalMb_ = new QSpinBox(general);
    maxTotalMb_->setRange(0, 2000);
    maxTotalMb_->setSuffix(QStringLiteral(" MB"));
    maxTotalMb_->setSpecialValueText(QStringLiteral("Unlimited"));
    language_ = new QComboBox(general);
    theme_ = new QComboBox(general);
    dbPath_ = new QLineEdit(general);
    dbPath_->setPlaceholderText(QString::fromStdString(service_.databasePath()));
    syncEnabled_ = new QCheckBox(QStringLiteral("Enable LAN sync server (GlobalClips, off by default)"), general);
    syncPort_ = new QSpinBox(general);
    syncPort_->setRange(1024, 65535);
    generalForm->addRow(autoStart_);
    generalForm->addRow(autoPaste_);
    generalForm->addRow(QStringLiteral("Max clips"), maxClips_);
    generalForm->addRow(QStringLiteral("Max total format data"), maxTotalMb_);
    generalForm->addRow(QStringLiteral("Language"), language_);
    generalForm->addRow(QStringLiteral("Theme"), theme_);
    generalForm->addRow(QStringLiteral("Database path (restart required)"), dbPath_);
    generalForm->addRow(syncEnabled_);
    generalForm->addRow(QStringLiteral("LAN sync port"), syncPort_);
    tabs->addTab(general, QStringLiteral("General"));

    // Quick paste tab.
    auto* quick = new QWidget(this);
    auto* quickForm = new QFormLayout(quick);
    hotkey_ = new QLineEdit(quick);
    hotkey_->setPlaceholderText(QStringLiteral("Ctrl+`"));
    scriptEnabled_ = new QCheckBox(QStringLiteral("Run ChaiScript after copy"), quick);
    script_ = new QLineEdit(quick);
    script_->setPlaceholderText(QStringLiteral("text = trim(text);"));
    quickForm->addRow(QStringLiteral("Global hotkey"), hotkey_);
    quickForm->addRow(scriptEnabled_);
    quickForm->addRow(QStringLiteral("On copy script"), script_);
    tabs->addTab(quick, QStringLiteral("Quick Paste"));

    // Copy buffers tab.
    auto* buffers = new QWidget(this);
    auto* buffersForm = new QFormLayout(buffers);
    copyBuffers_ = new QSpinBox(buffers);
    copyBuffers_->setRange(1, 16);
    buffersForm->addRow(QStringLiteral("Copy buffers"), copyBuffers_);
    tabs->addTab(buffers, QStringLiteral("Copy Buffers"));

    // Capture filtering tab.
    auto* capture = new QWidget(this);
    auto* captureForm = new QFormLayout(capture);
    ignoredFormats_ = new QLineEdit(capture);
    ignoredFormats_->setPlaceholderText(QStringLiteral("HTML Format, CF_DIB"));
    ignoredApps_ = new QLineEdit(capture);
    ignoredApps_->setPlaceholderText(QStringLiteral("KeePass, 1Password"));
    maxCaptureMb_ = new QSpinBox(capture);
    maxCaptureMb_->setRange(0, 1024);
    maxCaptureMb_->setSuffix(QStringLiteral(" MB"));
    maxCaptureMb_->setSpecialValueText(QStringLiteral("Unlimited"));
    captureForm->addRow(QStringLiteral("Ignored formats (comma separated)"), ignoredFormats_);
    captureForm->addRow(QStringLiteral("Ignored apps (comma separated)"), ignoredApps_);
    captureForm->addRow(QStringLiteral("Max size per capture"), maxCaptureMb_);
    tabs->addTab(capture, QStringLiteral("Capture"));

    // About tab.
    auto* about = new QWidget(this);
    auto* aboutLayout = new QVBoxLayout(about);
    aboutLayout->addWidget(new QLabel(
        QStringLiteral("RDitto cross-platform\nLocal-first clipboard manager"), about));
    aboutLayout->addWidget(new QLabel(QStringLiteral("Version 4.0.2"), about));
    aboutLayout->addStretch(1);
    tabs->addTab(about, QStringLiteral("About"));

    layout->addWidget(tabs, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        saveToConfig();
        emit settingsSaved();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    for (const auto& code : service_.availableLanguages()) {
        language_->addItem(QString::fromStdString(code));
    }
    theme_->addItem(QStringLiteral("System"));
    for (const auto& name : service_.availableThemes()) {
        theme_->addItem(QString::fromStdString(name));
    }
    loadFromConfig();
}

void SettingsDialog::loadFromConfig() {
    auto& config = service_.config();
    autoStart_->setChecked(
        service_.platform().autostart->isSupported()
            ? service_.platform().autostart->isEnabled()
            : config.getBool("General", "AutoStart", false));
    autoPaste_->setChecked(config.getBool("QuickPaste", "AutoPaste", true));
    maxClips_->setValue(config.getInt("General", "MaxClips", 0));
    maxTotalMb_->setValue(config.getInt("General", "MaxTotalBytes", 0) / (1024 * 1024));
    ignoredFormats_->setText(QString::fromStdString(
        config.getString("Capture", "IgnoredFormats", "")));
    ignoredApps_->setText(QString::fromStdString(
        config.getString("Capture", "IgnoredApps", "")));
    maxCaptureMb_->setValue(config.getInt("Capture", "MaxBytes", 0) / (1024 * 1024));
    language_->setCurrentText(QString::fromStdString(
        config.getString("Appearance", "Language", "English")));
    theme_->setCurrentText(QString::fromStdString(
        config.getString("Appearance", "Theme", "Classic")));
    hotkey_->setText(QString::fromStdString(
        config.getString("QuickPaste", "Hotkey", "Ctrl+`")));
    scriptEnabled_->setChecked(config.getBool("Scripts", "Enabled", false));
    script_->setText(QString::fromStdString(config.getString("Scripts", "OnCopy", "")));
    copyBuffers_->setValue(config.getInt("General", "CopyBufferCount", 1));
    dbPath_->setText(QString::fromStdString(config.getString("General", "DBPath", "")));
    syncEnabled_->setChecked(config.getBool("Sync", "Enabled", false));
    syncPort_->setValue(config.getInt("Sync", "Port", 8848));
}

void SettingsDialog::saveToConfig() {
    auto& config = service_.config();
    config.setBool("General", "AutoStart", autoStart_->isChecked());
    config.setInt("General", "MaxClips", maxClips_->value());
    config.setInt("General", "MaxTotalBytes", maxTotalMb_->value() * 1024 * 1024);
    config.setString("Capture", "IgnoredFormats", ignoredFormats_->text().toStdString());
    config.setString("Capture", "IgnoredApps", ignoredApps_->text().toStdString());
    config.setInt("Capture", "MaxBytes", maxCaptureMb_->value() * 1024 * 1024);
    config.setString("Appearance", "Language", language_->currentText().toStdString());
    config.setString("Appearance", "Theme", theme_->currentText().toStdString());
    config.setBool("QuickPaste", "AutoPaste", autoPaste_->isChecked());
    config.setString("QuickPaste", "Hotkey", hotkey_->text().toStdString());
    config.setBool("Scripts", "Enabled", scriptEnabled_->isChecked());
    config.setString("Scripts", "OnCopy", script_->text().toStdString());
    config.setInt("General", "CopyBufferCount", copyBuffers_->value());
    config.setString("General", "DBPath", dbPath_->text().toStdString());
    config.setBool("Sync", "Enabled", syncEnabled_->isChecked());
    config.setInt("Sync", "Port", syncPort_->value());
    config.save();

    auto& autostart = *service_.platform().autostart;
    if (autostart.isSupported()) {
        autostart.setEnabled(autoStart_->isChecked(),
                             QCoreApplication::applicationFilePath().toStdString());
    }
}

} // namespace ditto::ui
