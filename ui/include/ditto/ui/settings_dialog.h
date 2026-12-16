#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

namespace ditto::ui {

class AppService;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(AppService& service, QWidget* parent = nullptr);

    void loadFromConfig();

signals:
    void settingsSaved();

private slots:
    void saveToConfig();

private:
    AppService& service_;
    QCheckBox* autoStart_ = nullptr;
    QCheckBox* autoPaste_ = nullptr;
    QSpinBox* maxClips_ = nullptr;
    QComboBox* language_ = nullptr;
    QComboBox* theme_ = nullptr;
    QLineEdit* hotkey_ = nullptr;
    QCheckBox* scriptEnabled_ = nullptr;
    QLineEdit* script_ = nullptr;
    QSpinBox* copyBuffers_ = nullptr;
    QLineEdit* dbPath_ = nullptr;
    QCheckBox* syncEnabled_ = nullptr;
    QSpinBox* syncPort_ = nullptr;
    QSpinBox* maxTotalMb_ = nullptr;
    QLineEdit* ignoredFormats_ = nullptr;
    QLineEdit* ignoredApps_ = nullptr;
    QSpinBox* maxCaptureMb_ = nullptr;
};

} // namespace ditto::ui
