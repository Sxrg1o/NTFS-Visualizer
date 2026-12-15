#include "widgets/mft_sector/views/structured/mft_detail_inspector.h"

#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

#include "widgets/mft_sector/views/structured/special_structure_widgets.h"

MFTDetailInspector::MFTDetailInspector(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    scroll_area_ = new QScrollArea(this);
    scroll_area_->setWidgetResizable(true);
    scroll_area_->setObjectName("structureScrollArea");
    auto* content = new QWidget();
    content_layout_ = new QVBoxLayout(content);
    content_layout_->setContentsMargins(5, 5, 5, 5);
    content_layout_->setSpacing(12);
    content_layout_->setAlignment(Qt::AlignTop);
    scroll_area_->setWidget(content);
    layout->addWidget(scroll_area_, 1);
}

void MFTDetailInspector::clear() {
    while (QLayoutItem* item = content_layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
    blocks_.clear();
}

void MFTDetailInspector::loadDetails(const logic::MFTEntryLayout& layout) {
    clear();
    auto* header = new MFTHeaderWidget(layout);
    content_layout_->addWidget(header);
    blocks_["header"] = header;

    for (size_t i = 0; i < layout.attributes.size(); i++) {
        const QString id = QStringLiteral("attr_%1").arg(i);
        auto* widget = new AttributeLayoutWidget(id, layout.attributes[i]);
        connect(widget, &AttributeLayoutWidget::entryRequested, this, &MFTDetailInspector::entryRequested);
        content_layout_->addWidget(widget);
        blocks_[id] = widget;
    }

    if (layout.header.used_size > layout.end_marker_offset) {
        auto* end = new SimpleBlockWidget("MFTHeaderBlock",
            tr("End of attributes marker 0xFFFFFFFF (offset %1)").arg(layout.end_marker_offset));
        content_layout_->addWidget(end);
        blocks_["end"] = end;
    }
    if (layout.free_space_size > 0) {
        auto* free = new SimpleBlockWidget("FreeSpaceBlock", tr("Unused Free Space (%1 bytes)").arg(layout.free_space_size));
        content_layout_->addWidget(free);
        blocks_["free_space"] = free;
    }
}

void MFTDetailInspector::highlightAndScrollToBlock(const QString& block_id) {
    for (QWidget* widget : std::as_const(blocks_)) {
        widget->setProperty("highlighted", false);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
    }
    if (QWidget* target = blocks_.value(block_id)) {
        target->setProperty("highlighted", true);
        target->style()->unpolish(target);
        target->style()->polish(target);
        scroll_area_->ensureWidgetVisible(target, 50, 50);
    }
}
