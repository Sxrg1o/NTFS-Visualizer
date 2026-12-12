#include "widgets/common/flag_color_delegate.h"

#include <QPainter>

#include "theme/theme.h"

namespace {

QColor colorFor(const QString& word) {
    const Theme::Colors& theme = Theme::colors();
    QString key = word.toUpper();
    key.replace('-', '_');
    if (key == "SYSTEM") return theme.blue;
    if (key == "ARCHIVE") return theme.orange;
    if (key == "READ_ONLY") return theme.muted;
    if (key == "HIDDEN") return theme.green;
    if (key == "DIRECTORY") return theme.red;
    if (key == "SPARSE") return theme.purple;
    if (key == "COMPRESSED") return theme.teal;
    return theme.text;
}

} // namespace

void MultiColorFlagsDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    painter->save();

    const bool selected = opt.state & QStyle::State_Selected;
    if (selected) painter->fillRect(opt.rect, opt.palette.highlight());

    const QString flags = index.data(Qt::DisplayRole).toString();
    QRect rect = opt.rect.adjusted(5, 0, 0, 0);
    const QFontMetrics metrics = painter->fontMetrics();
    for (const QString& word : flags.split(' ', Qt::SkipEmptyParts)) {
        painter->setPen(selected ? opt.palette.highlightedText().color() : colorFor(word));
        painter->drawText(rect, Qt::AlignVCenter, word);
        rect.setLeft(rect.left() + metrics.horizontalAdvance(word + ' '));
    }
    painter->restore();
}

QSize MultiColorFlagsDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    const QString flags = index.data(Qt::DisplayRole).toString();
    if (flags.isEmpty()) return QStyledItemDelegate::sizeHint(option, index);
    return QSize(option.fontMetrics.horizontalAdvance(flags) + 10, option.fontMetrics.height());
}
