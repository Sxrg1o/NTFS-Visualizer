#include "widgets/mft_sector/views/structured/structured_view.h"

#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include "utils/format.h"
#include "widgets/mft_sector/views/structured/mft_block_visualizer.h"
#include "widgets/mft_sector/views/structured/mft_detail_inspector.h"

SplitMFTView::SplitMFTView(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(15, 15, 15, 15);
    layout->setSpacing(10);

    auto* back = new QPushButton(tr("← Back to MFT Table"), this);
    back->setObjectName("actionButton");
    back->setCursor(Qt::PointingHandCursor);
    connect(back, &QPushButton::clicked, this, &SplitMFTView::backRequested);

    title_ = new QLabel(tr("MFT Entry Structure"), this);
    title_->setObjectName("detailsTitle");
    title_->setWordWrap(true);
    layout->addWidget(back, 0, Qt::AlignLeft);
    layout->addWidget(title_);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    visualizer_ = new MFTBlockVisualizer(splitter);
    inspector_ = new MFTDetailInspector(splitter);
    splitter->addWidget(visualizer_);
    splitter->addWidget(inspector_);
    splitter->setSizes({250, 750});
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    connect(visualizer_, &MFTBlockVisualizer::blockHovered, inspector_, &MFTDetailInspector::highlightAndScrollToBlock);
    connect(visualizer_, &MFTBlockVisualizer::blockClicked, inspector_, &MFTDetailInspector::highlightAndScrollToBlock);
    connect(inspector_, &MFTDetailInspector::entryRequested, this, &SplitMFTView::entryRequested);
}

void SplitMFTView::loadData(const logic::MFTEntrySummary& entry, const logic::MFTEntryLayout& layout) {
    title_->setText(tr("MFT Entry Structure %1: %2  —  %3 of %4 bytes used")
                        .arg(entry.entry_number).arg(fmt::qs(entry.file_name))
                        .arg(layout.header.used_size).arg(layout.entry_size));
    visualizer_->loadLayout(layout);
    inspector_->loadDetails(layout);
}
