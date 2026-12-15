#include "widgets/mft_sector/views/index/node_visualizer.h"

#include "theme/theme.h"

#include <QFontMetrics>
#include <QPainter>
#include <QStyleOption>

#include "logic/ntfs_models.h"
#include "utils/format.h"

namespace {
constexpr int kBoxHeight = 30;
constexpr int kVerticalGap = 10;
constexpr int kHorizontalGap = 15;
constexpr int kTopMargin = 10;
constexpr int kBottomMargin = 20;
constexpr int kSideMargin = 20;
constexpr int kParentChildSpacing = 30;
constexpr int kMaxLabelChars = 48;

QFont visualizerFont() {
    QFont font;
    font.setPointSize(8);
    return font;
}
} // namespace

NodeVisualizerWidget::NodeVisualizerWidget(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
    setAttribute(Qt::WA_StyledBackground, true);
}

QString NodeVisualizerWidget::label(const logic::IndexTreeDisplayNode* node) const {
    QString text = fmt::qs(node->display_text);
    if (text.size() > kMaxLabelChars) text = text.left(kMaxLabelChars - 1) + QChar(0x2026);
    return text;
}

void NodeVisualizerWidget::setNodeData(const logic::IndexTreeDisplayNode* node) {
    node_ = node;
    cached_size_ = calculateRequiredSize();
    updateGeometry();
    update();
}

QSize NodeVisualizerWidget::calculateRequiredSize() const {
    if (!node_) return {200, 120};
    const QFontMetrics metrics(visualizerFont());
    int max_left = 0, max_right = 0;
    for (size_t i = 0; i < node_->children.size(); i++) {
        const int width = metrics.horizontalAdvance(label(node_->children[i].get())) + 20;
        (i % 2 == 0 ? max_left : max_right) = std::max(i % 2 == 0 ? max_left : max_right, width);
    }
    const int children_width = max_left + max_right + kHorizontalGap * 2;
    const int parent_width = metrics.horizontalAdvance(label(node_)) + 20;
    const int width = std::max(parent_width, children_width) + kSideMargin * 2;

    int height = kTopMargin + kBoxHeight + kParentChildSpacing + kBottomMargin;
    const int rows = static_cast<int>((node_->children.size() + 1) / 2);
    if (rows > 0) height += rows * (kBoxHeight + kVerticalGap) - kVerticalGap;
    return {width, height};
}

QSize NodeVisualizerWidget::sizeHint() const { return cached_size_; }
QSize NodeVisualizerWidget::minimumSizeHint() const { return cached_size_; }

void NodeVisualizerWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    QStyleOption option;
    option.initFrom(this);
    style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);   // Stylesheet background
    if (!node_) return;

    painter.setRenderHint(QPainter::Antialiasing);
    painter.setFont(visualizerFont());
    const QFontMetrics metrics(visualizerFont());
    const Theme::Colors& theme = Theme::colors();
    const QColor node_color = theme.surface2, pen_color = theme.subtle, text_color = theme.text;
    const QPen line_pen(pen_color, 1);

    auto draw_box = [&](const QRect& rect, const QString& text) {
        painter.setBrush(node_color);
        painter.setPen(pen_color);
        painter.drawRoundedRect(rect, 5, 5);
        painter.setPen(text_color);
        painter.drawText(rect, Qt::AlignCenter, text);
    };

    const QString parent_text = label(node_);
    const int parent_width = metrics.horizontalAdvance(parent_text) + 20;
    const QRect parent_rect((width() - parent_width) / 2, kTopMargin, parent_width, kBoxHeight);
    draw_box(parent_rect, parent_text);
    if (node_->children.empty()) return;

    const int spine_x = width() / 2;
    const int parent_exit_y = parent_rect.bottom();
    int current_y = parent_exit_y + kParentChildSpacing;
    int spine_end_y = current_y;

    for (size_t i = 0; i < node_->children.size(); i++) {
        const QString text = label(node_->children[i].get());
        const int child_width = metrics.horizontalAdvance(text) + 20;
        const int child_y = current_y;
        const int mid_y = child_y + kBoxHeight / 2;
        int child_x;
        painter.setPen(line_pen);
        if (i % 2 == 0) {
            child_x = spine_x - kHorizontalGap - child_width;
            painter.drawLine(spine_x, mid_y, child_x + child_width, mid_y);
        } else {
            child_x = spine_x + kHorizontalGap;
            painter.drawLine(spine_x, mid_y, child_x, mid_y);
            current_y += kBoxHeight + kVerticalGap;
        }
        draw_box(QRect(child_x, child_y, child_width, kBoxHeight), text);
        spine_end_y = mid_y;
    }
    painter.setPen(line_pen);
    painter.drawLine(spine_x, parent_exit_y, spine_x, spine_end_y);
}
