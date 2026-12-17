#include "ditto/ui/quick_paste_dialog.h"

#include <algorithm>
#include <string>

#include <QDateTime>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QScreen>
#include <QVBoxLayout>

#include "ditto/ui/app_service.h"

namespace ditto::ui {

QuickPasteDialog::QuickPasteDialog(AppService& service, QWidget* parent)
    : QDialog(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      service_(service) {
    setWindowTitle(QStringLiteral("RDitto Quick Paste"));
    resize(520, 360);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(QStringLiteral("Search..."));
    search_->installEventFilter(this);
    list_ = new QListWidget(this);
    list_->setAlternatingRowColors(true);
    layout->addWidget(search_);
    layout->addWidget(list_, 1);

    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(search_, &QLineEdit::returnPressed, this, &QuickPasteDialog::activateCurrent);
    connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { activateCurrent(); });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { activateCurrent(); });
    retranslateUi();
}

void QuickPasteDialog::retranslateUi() {
    setWindowTitle(QString::fromStdString(service_.language().translate("Quick Paste")));
    search_->setPlaceholderText(QString::fromStdString(service_.language().translate("Search")));
}

void QuickPasteDialog::showAndFocus() {
    refresh();
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect geometry = screen->availableGeometry();
        move(geometry.center() - rect().center());
    }
    show();
    raise();
    activateWindow();
    search_->setFocus();
    search_->selectAll();
    if (list_->count() > 0) {
        list_->setCurrentRow(0);
    }
}

void QuickPasteDialog::refresh() {
    auto clips = service_.listClips(search_->text().toStdString(), core::SearchMode::Plain, -1);
    list_->clear();
    int shown = 0;
    for (const auto& clip : clips) {
        if (shown++ >= 100) break;
        std::string preview = clip.text;
        std::replace(preview.begin(), preview.end(), '\n', ' ');
        std::replace(preview.begin(), preview.end(), '\r', ' ');
        if (preview.size() > 120) preview = preview.substr(0, 120) + "...";
        QString label = QString::fromStdString((clip.pinned() ? "\u2605 " : "") + preview);
        label += QStringLiteral("   \u00b7 ") +
                 QDateTime::fromMSecsSinceEpoch(clip.date).toString("MM-dd HH:mm");
        auto* item = new QListWidgetItem(label, list_);
        item->setData(Qt::UserRole, QVariant::fromValue<qlonglong>(clip.id));
    }
    if (list_->count() > 0) {
        list_->setCurrentRow(0);
    }
}

void QuickPasteDialog::activateCurrent() {
    QListWidgetItem* item = list_->currentItem();
    if (!item) return;
    const qlonglong id = item->data(Qt::UserRole).toLongLong();
    hide();
    emit clipActivated(id);
}

void QuickPasteDialog::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        hide();
        return;
    }
    QDialog::keyPressEvent(event);
}

bool QuickPasteDialog::eventFilter(QObject* watched, QEvent* event) {
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Down) {
            list_->setFocus();
            if (list_->count() > 0 && list_->currentRow() < 0) {
                list_->setCurrentRow(0);
            }
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

} // namespace ditto::ui
