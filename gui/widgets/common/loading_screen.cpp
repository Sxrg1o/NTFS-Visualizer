#include "widgets/common/loading_screen.h"

#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>

LoadingScreen::LoadingScreen(QWidget* parent) : QWidget(parent) {
    setObjectName("loadingScreen");
    auto* layout = new QVBoxLayout(this);
    layout->setAlignment(Qt::AlignCenter);
    layout->setContentsMargins(50, 50, 50, 50);

    title_ = new QLabel(tr("Processing Image..."), this);
    title_->setObjectName("loadingTitle");
    title_->setAlignment(Qt::AlignCenter);
    layout->addWidget(title_);
    layout->addSpacing(20);

    auto* progress = new QProgressBar(this);
    progress->setRange(0, 0);   // Indeterminate
    progress->setTextVisible(false);
    progress->setFixedWidth(400);
    layout->addWidget(progress, 0, Qt::AlignCenter);
    layout->addSpacing(10);

    subtitle_ = new QLabel(tr("This may take a moment for large images."), this);
    subtitle_->setObjectName("loadingSubtitle");
    subtitle_->setAlignment(Qt::AlignCenter);
    layout->addWidget(subtitle_);
}

void LoadingScreen::setTitle(const QString& text) { title_->setText(text); }
void LoadingScreen::setSubtitle(const QString& text) { subtitle_->setText(text); }
