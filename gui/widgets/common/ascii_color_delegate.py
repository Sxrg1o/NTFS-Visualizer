from PyQt6.QtWidgets import QStyledItemDelegate, QStyle
from PyQt6.QtGui import QFont, QFontMetrics
from PyQt6.QtCore import Qt, QSize

class AsciiColorDelegate(QStyledItemDelegate):
    def __init__(self, hex_font: QFont, color_palette: dict, parent=None):
        super().__init__(parent)
        self.hex_font = hex_font
        self.color_palette = color_palette

    def paint(self, painter, option, index):
        if index.column() != 17:
            super().paint(painter, option, index)
            return

        data = index.data(Qt.ItemDataRole.DisplayRole)
        if not isinstance(data, tuple) or len(data) != 3:
            super().paint(painter, option, index)
            return

        row_bytes, row_color_map, row_start_offset = data

        if painter:
            painter.save()
            painter.setFont(self.hex_font)

            if option.state & QStyle.StateFlag.State_Selected:
                painter.fillRect(option.rect, option.palette.highlight())
            else:
                painter.fillRect(option.rect, option.palette.base())

            x_offset = option.rect.left() + 2
            font_metrics = painter.fontMetrics()
            text_baseline = option.rect.top() + font_metrics.ascent() + ((option.rect.height() - font_metrics.height()) // 2)


            for i in range(16):
                if i < len(row_bytes):
                    byte_value = row_bytes[i]
                    char = chr(byte_value) if 32 <= byte_value <= 126 else '.'

                    current_byte_global_offset = row_start_offset + i

                    color_key = row_color_map.get(current_byte_global_offset, "default")

                    if option.state & QStyle.StateFlag.State_Selected:
                        char_color = option.palette.highlightedText().color()
                    else:
                        char_color = self.color_palette.get(color_key, self.color_palette["default"])

                    painter.setPen(char_color)

                    char_width = font_metrics.horizontalAdvance(char)

                    painter.drawText(x_offset, text_baseline, char)
                    x_offset += char_width
                else:
                    break

            painter.restore()
        else:
            print("Invalid state")

    def sizeHint(self, option, index):
        if index.column() != 17:
            return super().sizeHint(option, index)

        font_metrics = QFontMetrics(self.hex_font)
        char_width = font_metrics.horizontalAdvance("W")
        char_height = font_metrics.height()

        width = (char_width * 16) + 4
        height = char_height + 4

        return QSize(width, height)
