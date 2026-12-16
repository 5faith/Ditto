#pragma once

#include <QMainWindow>

#include <cstdint>

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace ditto::ui {

class AppService;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(AppService& service, QWidget* parent = nullptr);

    void refresh();
    void applyTheme();
    void retranslateUi();

signals:
    void settingsRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void pasteSelected();
    void pastePlainSelected();
    void copySelected();
    void deleteSelected();
    void pinSelected();
    void createGroup();
    void assignBuffer();
    void importClips();
    void exportClips();
    void showStats();
    void showQrCode();
    void sendByEmail();

private:
    int64_t selectedClipId() const;

    AppService& service_;
    QLineEdit* search_ = nullptr;
    QComboBox* mode_ = nullptr;
    QComboBox* groupFilter_ = nullptr;
    QComboBox* bufferFilter_ = nullptr;
    QListWidget* list_ = nullptr;
    QPushButton* pasteButton_ = nullptr;
    QPushButton* copyButton_ = nullptr;
    QPushButton* pinButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QPushButton* newGroupButton_ = nullptr;
    QPushButton* assignButton_ = nullptr;
    QPushButton* settingsButton_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QAction* importAction_ = nullptr;
    QAction* exportAction_ = nullptr;
    QAction* statsAction_ = nullptr;
    QAction* qrAction_ = nullptr;
    QAction* emailAction_ = nullptr;
    QAction* pasteAction_ = nullptr;
    QAction* pastePlainAction_ = nullptr;
    QAction* copyAction_ = nullptr;
    QAction* deleteAction_ = nullptr;
};

} // namespace ditto::ui
