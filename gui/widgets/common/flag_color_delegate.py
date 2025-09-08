from PyQt6.QtWidgets import QStyledItemDelegate, QStyle
from PyQt6.QtGui import QPainter
from PyQt6.QtCore import Qt

class MultiColorFlagsDelegate(QStyledItemDelegate):
    def __init__(self, color_map: dict, parent=None):
        super().__init__(parent)
        self.color_map = color_map

    def paint(self, painter: QPainter | None, option, index):
        self.initStyleOption(option, index)
        assert painter is not None
        painter.save()

        if option.state & QStyle.StateFlag.State_Selected:
            painter.fillRect(option.rect, option.palette.highlight())

        flags_string = index.data(Qt.ItemDataRole.DisplayRole)
        words = flags_string.split()

        x_pos = option.rect.left() + 5
        y_pos = option.rect.top()

        font_metrics = painter.fontMetrics()

        for word in words:
            color_key = word.upper().replace("-", "_")
            color = self.color_map.get(color_key, self.color_map["DEFAULT"])

            if option.state & QStyle.StateFlag.State_Selected:
                 painter.setPen(option.palette.highlightedText().color())
            else:
                 painter.setPen(color)

            text_rect = font_metrics.boundingRect(option.rect, Qt.AlignmentFlag.AlignVCenter, word)
            painter.drawText(x_pos, y_pos + text_rect.height(), word)

            x_pos += font_metrics.horizontalAdvance(word + " ")

        painter.restore()
