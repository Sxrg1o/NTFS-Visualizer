#include "widgets/welcome.h"

#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

WelcomeScreen::WelcomeScreen(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);

    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(50, 50, 50, 50);
    main_layout->addStretch(1);

    auto* title = new QLabel(tr("Welcome!"), this);
    title->setObjectName("welcomeTitle");
    title->setAlignment(Qt::AlignCenter);
    main_layout->addWidget(title);

    auto* subtitle = new QLabel(tr("To start, select File > Open or drag an NTFS or FAT image anywhere on this screen"), this);
    subtitle->setObjectName("welcomeSubtitle");
    subtitle->setAlignment(Qt::AlignCenter);
    main_layout->addWidget(subtitle);
    main_layout->addSpacing(40);

    drop_zone_ = new QFrame(this);
    drop_zone_->setObjectName("dropZoneFrame");
    drop_zone_->setMinimumSize(450, 250);
    drop_zone_->setMaximumSize(600, 300);
    auto* drop_layout = new QVBoxLayout(drop_zone_);
    drop_layout->setAlignment(Qt::AlignCenter);

    auto* icon = new QLabel(drop_zone_);
    icon->setPixmap(style()->standardIcon(QStyle::SP_DriveHDIcon).pixmap(80, 80));
    icon->setAlignment(Qt::AlignCenter);
    icon->setObjectName("dropZoneLabel");

    auto make_label = [&](const QString& text) {
        auto* label = new QLabel(text, drop_zone_);
        label->setAlignment(Qt::AlignCenter);
        label->setObjectName("dropZoneLabel");
        return label;
    };

    auto* examine = new QPushButton(tr("Examine..."), drop_zone_);
    examine->setObjectName("primaryButton");
    examine->setCursor(Qt::PointingHandCursor);
    connect(examine, &QPushButton::clicked, this, &WelcomeScreen::openFileDialog);

    drop_layout->addStretch(1);
    drop_layout->addWidget(icon);
    drop_layout->addWidget(make_label(tr("Drag your disk image here")));
    drop_layout->addWidget(make_label(tr("or")));
    drop_layout->addWidget(examine);
    drop_layout->addStretch(1);

    auto* row = new QHBoxLayout();
    row->addStretch(1);
    row->addWidget(drop_zone_);
    row->addStretch(1);
    main_layout->addLayout(row);
    main_layout->addStretch(2);
}

void WelcomeScreen::openFileDialog() {
    const QString path = QFileDialog::getOpenFileName(this, tr("Select Disk Image"), QString(),
                                                      tr("Disk Images (*.img *.dd *.raw *.bin *.001);;All Files (*)"));
    if (!path.isEmpty()) emit imageSelected(path);
}

void WelcomeScreen::setDragging(bool dragging) {
    drop_zone_->setProperty("dragging", dragging);
    drop_zone_->style()->unpolish(drop_zone_);
    drop_zone_->style()->polish(drop_zone_);
}

void WelcomeScreen::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData() && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        setDragging(true);
    } else {
        event->ignore();
    }
}

void WelcomeScreen::dragLeaveEvent(QDragLeaveEvent*) {
    setDragging(false);
}

void WelcomeScreen::dropEvent(QDropEvent* event) {
    setDragging(false);
    if (!event->mimeData() || event->mimeData()->urls().isEmpty()) return;
    const QString path = event->mimeData()->urls().first().toLocalFile();
    if (!path.isEmpty() && !QFileInfo(path).isDir()) emit imageSelected(path);
}
