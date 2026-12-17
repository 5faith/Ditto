#include "ditto/ui/main_window.h"

#include <algorithm>
#include <string>

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include "ditto/core/qr.h"
#include "ditto/core/theme.h"
#include "ditto/ui/app_service.h"

namespace ditto::ui {

MainWindow::MainWindow(AppService& service, QWidget* parent)
    : QMainWindow(parent), service_(service) {
    setWindowTitle(QStringLiteral("RDitto"));
    resize(720, 520);

    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);

    auto* top = new QHBoxLayout();
    search_ = new QLineEdit(central);
    search_->setPlaceholderText(service_.language().translate("Search").c_str());
    search_->setClearButtonEnabled(true);
    mode_ = new QComboBox(central);
    mode_->addItem(QStringLiteral("Plain"));
    mode_->addItem(QStringLiteral("Wildcard"));
    mode_->addItem(QStringLiteral("Regex"));
    groupFilter_ = new QComboBox(central);
    bufferFilter_ = new QComboBox(central);
    top->addWidget(search_, 1);
    top->addWidget(mode_);
    top->addWidget(groupFilter_);
    top->addWidget(bufferFilter_);
    layout->addLayout(top);

    list_ = new QListWidget(central);
    list_->setAlternatingRowColors(true);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(list_, 1);

    auto* buttons = new QHBoxLayout();
    pasteButton_ = new QPushButton(QStringLiteral("Paste"), central);
    copyButton_ = new QPushButton(QStringLiteral("Copy"), central);
    pinButton_ = new QPushButton(QStringLiteral("Pin"), central);
    deleteButton_ = new QPushButton(QStringLiteral("Delete"), central);
    newGroupButton_ = new QPushButton(QStringLiteral("New Group"), central);
    assignButton_ = new QPushButton(QStringLiteral("Add to Buffer"), central);
    settingsButton_ = new QPushButton(QStringLiteral("Options"), central);
    buttons->addWidget(pasteButton_);
    buttons->addWidget(copyButton_);
    buttons->addWidget(pinButton_);
    buttons->addWidget(deleteButton_);
    buttons->addWidget(newGroupButton_);
    buttons->addWidget(assignButton_);
    buttons->addStretch(1);
    buttons->addWidget(settingsButton_);
    layout->addLayout(buttons);

    statusLabel_ = new QLabel(central);
    layout->addWidget(statusLabel_);
    setCentralWidget(central);
    statusBar();

    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(search_, &QLineEdit::returnPressed, this, &MainWindow::pasteSelected);
    connect(mode_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });
    connect(groupFilter_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });
    connect(bufferFilter_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refresh(); });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { pasteSelected(); });
    connect(pasteButton_, &QPushButton::clicked, this, &MainWindow::pasteSelected);
    connect(copyButton_, &QPushButton::clicked, this, &MainWindow::copySelected);
    connect(pinButton_, &QPushButton::clicked, this, &MainWindow::pinSelected);
    connect(deleteButton_, &QPushButton::clicked, this, &MainWindow::deleteSelected);
    connect(newGroupButton_, &QPushButton::clicked, this, &MainWindow::createGroup);
    connect(assignButton_, &QPushButton::clicked, this, &MainWindow::assignBuffer);
    connect(settingsButton_, &QPushButton::clicked, this, &MainWindow::settingsRequested);

    auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    importAction_ = fileMenu->addAction(QStringLiteral("Import..."));
    exportAction_ = fileMenu->addAction(QStringLiteral("Export..."));
    connect(importAction_, &QAction::triggered, this, &MainWindow::importClips);
    connect(exportAction_, &QAction::triggered, this, &MainWindow::exportClips);
    auto* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
    pasteAction_ = editMenu->addAction(QStringLiteral("Paste"));
    pastePlainAction_ = editMenu->addAction(QStringLiteral("Paste as Plain Text"));
    copyAction_ = editMenu->addAction(QStringLiteral("Copy"));
    deleteAction_ = editMenu->addAction(QStringLiteral("Delete"));
    connect(pasteAction_, &QAction::triggered, this, &MainWindow::pasteSelected);
    connect(pastePlainAction_, &QAction::triggered, this, &MainWindow::pastePlainSelected);
    connect(copyAction_, &QAction::triggered, this, &MainWindow::copySelected);
    connect(deleteAction_, &QAction::triggered, this, &MainWindow::deleteSelected);
    auto* toolsMenu = menuBar()->addMenu(QStringLiteral("&Tools"));
    statsAction_ = toolsMenu->addAction(QStringLiteral("Statistics"));
    qrAction_ = toolsMenu->addAction(QStringLiteral("Show QR Code"));
    emailAction_ = toolsMenu->addAction(QStringLiteral("Send by Email"));
    connect(statsAction_, &QAction::triggered, this, &MainWindow::showStats);
    connect(qrAction_, &QAction::triggered, this, &MainWindow::showQrCode);
    connect(emailAction_, &QAction::triggered, this, &MainWindow::sendByEmail);

    retranslateUi();
    applyTheme();
}

void MainWindow::retranslateUi() {
    auto t = [this](const char* key) {
        return QString::fromStdString(service_.language().translate(key));
    };
    setWindowTitle(t("Ditto"));
    search_->setPlaceholderText(t("Search"));
    pasteButton_->setText(t("Paste"));
    copyButton_->setText(t("Copy"));
    pinButton_->setText(t("Pin"));
    deleteButton_->setText(t("Delete"));
    newGroupButton_->setText(t("New Group"));
    assignButton_->setText(t("Add to Buffer"));
    settingsButton_->setText(t("Options"));
    importAction_->setText(t("Import") + QStringLiteral("..."));
    exportAction_->setText(t("Export") + QStringLiteral("..."));
    statsAction_->setText(t("Statistics"));
    pasteAction_->setText(t("Paste"));
    pastePlainAction_->setText(t("Paste as Plain Text"));
    copyAction_->setText(t("Copy"));
    deleteAction_->setText(t("Delete"));
    qrAction_->setText(t("Show QR Code"));
    emailAction_->setText(t("Send by Email"));
}

void MainWindow::applyTheme() {
    const core::Theme& theme = service_.theme();
    QPalette palette = this->palette();
    auto setColor = [&](QPalette::ColorRole role, const std::string& key, QColor fallback) {
        if (auto rgb = theme.rgb(key)) {
            auto [r, g, b] = *rgb;
            palette.setColor(role, QColor(r, g, b));
        } else {
            palette.setColor(role, fallback);
        }
    };
    setColor(QPalette::Base, "ListBoxOddRowsBG", QColor(255, 255, 255));
    setColor(QPalette::AlternateBase, "ListBoxEvenRowsBG", QColor(240, 240, 240));
    setColor(QPalette::Text, "ListBoxOddRowsText", QColor(0, 0, 0));
    setColor(QPalette::Highlight, "ListBoxSelectedBG", QColor(30, 116, 211));
    setColor(QPalette::HighlightedText, "ListBoxSelectedText", QColor(255, 255, 255));
    setPalette(palette);
}

void MainWindow::refresh() {
    // Refresh group list while preserving the current selection.
    const int64_t previousGroup = groupFilter_->currentData().isValid()
        ? groupFilter_->currentData().toLongLong() : -1;
    {
        QSignalBlocker blocker(groupFilter_);
        groupFilter_->clear();
        groupFilter_->addItem(QStringLiteral("All Clips"), QVariant::fromValue<qlonglong>(-1));
        for (const auto& group : service_.groups()) {
            groupFilter_->addItem(QString::fromStdString(group.text),
                                  QVariant::fromValue<qlonglong>(group.id));
        }
        int index = groupFilter_->findData(QVariant::fromValue<qlonglong>(previousGroup));
        groupFilter_->setCurrentIndex(index >= 0 ? index : 0);
    }

    const int previousBuffer = bufferFilter_->currentData().isValid()
        ? bufferFilter_->currentData().toInt() : -1;
    {
        QSignalBlocker blocker(bufferFilter_);
        bufferFilter_->clear();
        bufferFilter_->addItem(QStringLiteral("All Buffers"), QVariant::fromValue<qlonglong>(-1));
        int bufferCount = service_.config().getInt("General", "CopyBufferCount", 1);
        if (bufferCount < 1) bufferCount = 1;
        for (int i = 1; i <= bufferCount; ++i) {
            bufferFilter_->addItem(QStringLiteral("Buffer %1").arg(i), QVariant::fromValue<qlonglong>(i));
        }
        int index = bufferFilter_->findData(QVariant::fromValue<qlonglong>(previousBuffer));
        bufferFilter_->setCurrentIndex(index >= 0 ? index : 0);
    }

    core::SearchMode mode = core::SearchMode::Plain;
    if (mode_->currentIndex() == 1) mode = core::SearchMode::Wildcard;
    else if (mode_->currentIndex() == 2) mode = core::SearchMode::Regex;
    const int64_t parentId = groupFilter_->currentData().isValid()
        ? groupFilter_->currentData().toLongLong() : -1;
    const int copyBuffer = bufferFilter_->currentData().isValid()
        ? bufferFilter_->currentData().toInt() : -1;
    const std::string query = search_->text().toStdString();

    auto clips = service_.listClips(query, mode, parentId, copyBuffer);
    list_->clear();
    for (const auto& clip : clips) {
        std::string preview = clip.text;
        std::replace(preview.begin(), preview.end(), '\n', ' ');
        std::replace(preview.begin(), preview.end(), '\r', ' ');
        if (preview.size() > 140) preview = preview.substr(0, 140) + "...";
        QString label = QString::fromStdString((clip.pinned() ? "\u2605 " : "") + preview);
        const QString time = QDateTime::fromMSecsSinceEpoch(clip.date).toString("MM-dd HH:mm");
        label += QStringLiteral("   \u00b7 ") + time;
        auto* item = new QListWidgetItem(label, list_);
        item->setData(Qt::UserRole, QVariant::fromValue<qlonglong>(clip.id));
        item->setToolTip(QString::fromStdString(clip.text));
    }
    if (list_->count() > 0) {
        list_->setCurrentRow(0);
    }
    statusLabel_->setText(QString::fromStdString(std::to_string(clips.size()) + " clips"));
}

int64_t MainWindow::selectedClipId() const {
    QListWidgetItem* item = list_->currentItem();
    if (!item) return 0;
    return item->data(Qt::UserRole).toLongLong();
}

void MainWindow::pasteSelected() {
    const int64_t id = selectedClipId();
    if (id <= 0) return;
    service_.activateClip(id, service_.autoPasteEnabled());
    hide();
}

void MainWindow::pastePlainSelected() {
    const int64_t id = selectedClipId();
    if (id <= 0) return;
    service_.activateClip(id, service_.autoPasteEnabled(), true);
    hide();
}

void MainWindow::copySelected() {
    const int64_t id = selectedClipId();
    if (id > 0) {
        service_.copyClip(id);
    }
}

void MainWindow::deleteSelected() {
    const int64_t id = selectedClipId();
    if (id > 0) {
        service_.deleteClip(id);
    }
}

void MainWindow::pinSelected() {
    const int64_t id = selectedClipId();
    if (id > 0) {
        service_.togglePin(id);
    }
}

void MainWindow::createGroup() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("New Group"),
                                         QStringLiteral("Group name:"), QLineEdit::Normal,
                                         QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    service_.repository().createGroup(name.toStdString(), 0);
    refresh();
}

void MainWindow::assignBuffer() {
    const int64_t id = selectedClipId();
    if (id <= 0) return;
    int bufferCount = service_.config().getInt("General", "CopyBufferCount", 1);
    if (bufferCount < 1) bufferCount = 1;
    int defaultBuffer = bufferFilter_->currentData().isValid()
        ? bufferFilter_->currentData().toInt() : 1;
    if (defaultBuffer < 1) defaultBuffer = 1;
    bool ok = false;
    int buffer = QInputDialog::getInt(this, QStringLiteral("Add to Buffer"),
                                      QStringLiteral("Buffer number:"), defaultBuffer,
                                      1, bufferCount, 1, &ok);
    if (!ok) return;
    if (service_.assignClipToBuffer(id, buffer)) {
        statusLabel_->setText(QStringLiteral("Assigned clip to buffer %1").arg(buffer));
        refresh();
    }
}

void MainWindow::importClips() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Import Clips"), QString(),
        QStringLiteral("RDitto export (*.xml);;All files (*)"));
    if (path.isEmpty()) return;
    int imported = service_.importFromFile(path.toStdString());
    if (imported >= 0) {
        QMessageBox::information(this, QStringLiteral("Import"),
                                 QStringLiteral("Imported %1 clips.").arg(imported));
        refresh();
    }
}

void MainWindow::exportClips() {
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export Clips"), QStringLiteral("RDitto-export.xml"),
        QStringLiteral("RDitto export (*.xml);;All files (*)"));
    if (path.isEmpty()) return;
    int count = service_.exportToFile(path.toStdString());
    if (count >= 0) {
        QMessageBox::information(this, QStringLiteral("Export"),
                                 QStringLiteral("Exported %1 clips.").arg(count));
    }
}

void MainWindow::showStats() {
    const core::RepositoryStats stats = service_.stats();
    const QString summary = QStringLiteral(
        "Clips: %1\nGroups: %2\nCopy buffer entries: %3\nFormat data: %4 bytes")
        .arg(stats.clipCount)
        .arg(stats.groupCount)
        .arg(stats.copyBufferEntryCount)
        .arg(stats.formatBytes);
    QMessageBox::information(this, QStringLiteral("Statistics"), summary);
}

void MainWindow::showQrCode() {
    const int64_t id = selectedClipId();
    if (id <= 0) return;
    auto clip = service_.repository().clipById(id);
    if (!clip || clip->text.empty()) {
        QMessageBox::information(this, QStringLiteral("QR Code"),
                                 QStringLiteral("The selected clip has no text."));
        return;
    }
    try {
        core::QrMatrix matrix = core::generateQrCode(clip->text);
        const int margin = 4;
        const int scale = std::max(4, 280 / std::max(1, matrix.size));
        const int dimension = (matrix.size + margin * 2) * scale;
        QImage image(dimension, dimension, QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        for (int y = 0; y < matrix.size; ++y) {
            for (int x = 0; x < matrix.size; ++x) {
                if (matrix.at(x, y)) {
                    painter.drawRect((x + margin) * scale, (y + margin) * scale, scale, scale);
                }
            }
        }
        painter.end();

        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("QR Code"));
        auto* layout = new QVBoxLayout(&dialog);
        auto* imageLabel = new QLabel(&dialog);
        imageLabel->setPixmap(QPixmap::fromImage(image));
        layout->addWidget(imageLabel);
        dialog.exec();
    } catch (const std::exception& e) {
        QMessageBox::warning(this, QStringLiteral("QR Code"), QString::fromStdString(e.what()));
    }
}

void MainWindow::sendByEmail() {
    const int64_t id = selectedClipId();
    if (id <= 0) return;
    auto clip = service_.repository().clipById(id);
    if (!clip || clip->text.empty()) return;
    const QString body = QString::fromLatin1(QUrl::toPercentEncoding(QString::fromStdString(clip->text)));
    QDesktopServices::openUrl(QUrl(QStringLiteral("mailto:?subject=RDitto%20clip&body=") + body));
}

void MainWindow::closeEvent(QCloseEvent* event) {
    hide();
    event->ignore();
}

} // namespace ditto::ui
