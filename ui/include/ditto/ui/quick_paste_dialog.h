#pragma once

#include <QDialog>

class QLineEdit;
class QListWidget;

namespace ditto::ui {

class AppService;

class QuickPasteDialog : public QDialog {
    Q_OBJECT
public:
    explicit QuickPasteDialog(AppService& service, QWidget* parent = nullptr);

    void showAndFocus();
    void refresh();
    void retranslateUi();

signals:
    void clipActivated(qlonglong clipId);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void activateCurrent();

private:
    AppService& service_;
    QLineEdit* search_ = nullptr;
    QListWidget* list_ = nullptr;
};

} // namespace ditto::ui
