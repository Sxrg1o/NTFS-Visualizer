from PyQt6.QtWidgets import QStyledItemDelegate, QStyle
from PyQt6.QtGui import QPainter, QColor
from PyQt6.QtCore import Qt, QRect, QSize

class MultiColorFlagsDelegate(QStyledItemDelegate):
    ENTRY_TYPE_COLORS = {
        "SYSTEM": QColor("#569cd6"),
        "ARCHIVE": QColor("#ce9178"),
        "READ_ONLY": QColor("#808080"),
        "HIDDEN": QColor("#65cf63"),
        "DIRECTORY": QColor("#ed5c77"),
        "DEFAULT": QColor("#d4d4d4")
    }

    def __init__(self, parent=None):
        super().__init__(parent)

    def paint(self, painter: QPainter | None, option, index):
        self.initStyleOption(option, index)
        assert painter is not None
        painter.save()

        if option.state & QStyle.StateFlag.State_Selected:
            painter.fillRect(option.rect, option.palette.highlight())
        else:
            pass

        flags_string = index.data(Qt.ItemDataRole.DisplayRole)
        if not flags_string:
            painter.restore()
            return

        words = flags_string.split()

        current_rect = QRect(option.rect)
        current_rect.setLeft(current_rect.left() + 5)

        font_metrics = painter.fontMetrics()

        for word in words:
            color_key = word.upper().replace("-", "_")
            color = self.ENTRY_TYPE_COLORS.get(color_key, self.ENTRY_TYPE_COLORS["DEFAULT"])

            if option.state & QStyle.StateFlag.State_Selected:
                painter.setPen(option.palette.highlightedText().color())
            else:
                painter.setPen(color)

            word_width = font_metrics.horizontalAdvance(word + " ")

            painter.drawText(current_rect, Qt.AlignmentFlag.AlignVCenter, word)

            current_rect.setLeft(current_rect.left() + word_width)

        painter.restore()

    def sizeHint(self, option, index):
        self.initStyleOption(option, index)
        flags_string = index.data(Qt.ItemDataRole.DisplayRole)
        if not flags_string:
            return super().sizeHint(option, index)

        font_metrics = option.fontMetrics
        width = font_metrics.horizontalAdvance(flags_string) + 10
        height = font_metrics.height()
        return QSize(width, height)
