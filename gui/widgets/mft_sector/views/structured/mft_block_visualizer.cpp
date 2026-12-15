#include "widgets/mft_sector/views/structured/mft_block_visualizer.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include "theme/theme.h"
#include "utils/format.h"

namespace {
// Same tints as the blocks of the structured view (styles.css)
double tint() { return Theme::colors().dark ? 0.16 : 0.10; }
QColor kHeader() { return Theme::mix(Theme::colors().surface, Theme::colors().green, tint()); }
QColor kResident() { return Theme::mix(Theme::colors().surface, Theme::colors().blue, tint()); }
QColor kNonResident() { return Theme::mix(Theme::colors().surface, Theme::colors().orange, tint()); }
QColor kFreeBg() { return Theme::colors().surface; }
QColor kFreeBorder() { return Theme::colors().subtle; }
QColor kBorder() { return Theme::colors().borderStrong; }
QColor kHover() { return Theme::colors().accent; }
QColor kText() { return Theme::colors().text; }
}

MFTBlockVisualizer::MFTBlockVisualizer(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    QFont f = font();
    f.setPointSize(8);
    setFont(f);
    setMinimumWidth(200);
    // Block colors are resolved when the layout is loaded: rebuild them
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        if (layout_) loadLayout(*layout_);
    });
}

void MFTBlockVisualizer::loadLayout(const logic::MFTEntryLayout& layout) {
    layout_ = layout;
    blocks_.clear();
    hovered_ = "none";

    const auto& h = layout.header;
    blocks_.push_back({"header", tr("File Record Header"),
                       tr("Header + fixup array: bytes 0 - %1").arg(h.first_attr_off - 1),
                       0, h.first_attr_off, kHeader(), kBorder(), false, {}});
    for (size_t i = 0; i < layout.attributes.size(); i++) {
        const auto& attr = layout.attributes[i];
        QString name = fmt::qs(attr.name);
        if (!attr.custom_name.empty()) name += QStringLiteral(" (%1)").arg(fmt::qs(attr.custom_name));
        const bool resident = attr.header.resident_flag == 0;
        blocks_.push_back({QStringLiteral("attr_%1").arg(i), name,
                           tr("%1\nOffset %2, length %3 bytes, %4").arg(name).arg(attr.offset).arg(attr.header.length)
                               .arg(resident ? tr("resident") : tr("non-resident")),
                           attr.offset, attr.header.length, resident ? kResident() : kNonResident(), kBorder(), false, {}});
    }
    const uint64_t used = h.used_size;
    if (used > layout.end_marker_offset) {
        blocks_.push_back({"end", tr("End Marker"), tr("0xFFFFFFFF end marker at offset %1").arg(layout.end_marker_offset),
                           layout.end_marker_offset, used - layout.end_marker_offset, kHeader(), kBorder(), false, {}});
    }
    if (layout.free_space_size > 0) {
        blocks_.push_back({"free_space", tr("Unused Space"), tr("%1 unused bytes").arg(layout.free_space_size),
                           used, layout.free_space_size, kFreeBg(), kFreeBorder(), true, {}});
    }
    layoutBlocks();
    update();
}

void MFTBlockVisualizer::layoutBlocks() {
    if (!layout_) return;
    const QRect content = contentsRect().adjusted(10, 10, -10, -10);
    const double record_size = std::max<double>(layout_->entry_size, 1.0);
    for (Block& block : blocks_) {
        const int top = content.y() + static_cast<int>(block.offset / record_size * content.height());
        const int height = std::max(2, static_cast<int>(block.size / record_size * content.height()));
        block.rect = QRect(content.x(), top, content.width(), height);
    }
}

void MFTBlockVisualizer::paintEvent(QPaintEvent*) {
    if (!layout_) return;
    layoutBlocks();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Block& block : blocks_) {
        painter.save();
        QPen pen = block.id == hovered_ ? QPen(kHover(), 2) : QPen(block.border, 1);
        if (block.dashed) pen.setStyle(Qt::DashLine);
        painter.setPen(pen);
        painter.setBrush(block.color);
        painter.drawRect(block.rect);
        if (block.rect.height() > 14) {
            painter.setPen(kText());
            painter.drawText(block.rect, Qt::AlignCenter, block.label);
        }
        painter.restore();
    }
}

QString MFTBlockVisualizer::blockAt(const QPoint& pos) const {
    // Later blocks are drawn on top (tiny blocks may overlap the next one)
    for (auto it = blocks_.rbegin(); it != blocks_.rend(); ++it) {
        if (it->rect.contains(pos)) return it->id;
    }
    return "none";
}

void MFTBlockVisualizer::mouseMoveEvent(QMouseEvent* event) {
    const QString id = blockAt(event->pos());
    if (id != hovered_) {
        hovered_ = id;
        emit blockHovered(id);
        update();
    }
    for (const Block& block : blocks_) {
        if (block.id == id) {
            QToolTip::showText(event->globalPosition().toPoint(), block.tooltip, this);
            return;
        }
    }
    QToolTip::hideText();
}

void MFTBlockVisualizer::mousePressEvent(QMouseEvent* event) {
    const QString id = blockAt(event->pos());
    if (id != "none") emit blockClicked(id);
}

void MFTBlockVisualizer::leaveEvent(QEvent* event) {
    if (hovered_ != "none") {
        hovered_ = "none";
        emit blockHovered(hovered_);
        update();
    }
    QWidget::leaveEvent(event);
}
