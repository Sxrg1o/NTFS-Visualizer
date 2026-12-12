#include "widgets/common/flag_color_delegate.h"

#include <QHash>
#include <QPainter>

namespace {

QColor colorFor(const QString& word) {
    static const QHash<QString, QColor> colors = {
        {"SYSTEM", QColor("#569cd6")},
        {"ARCHIVE", QColor("#ce9178")},
        {"READ_ONLY", QColor("#808080")},
        {"HIDDEN", QColor("#65cf63")},
        {"DIRECTORY", QColor("#ed5c77")},
    };
    QString key = word.toUpper();
    key.replace('-', '_');
    return colors.value(key, QColor("#d4d4d4"));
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
