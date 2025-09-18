from PyQt6.QtWidgets import QWidget
from PyQt6.QtGui import QPainter, QColor, QPen, QFont, QFontMetrics
from PyQt6.QtCore import Qt
from logic.ntfs.models import IndexTreeDisplayNode

class NodeVisualizerWidget(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.node: IndexTreeDisplayNode | None = None
        self.setMinimumHeight(120)

    def set_node_data(self, node: IndexTreeDisplayNode | None):
        self.node = node
        self.update()

    def paintEvent(self, a0):
        super().paintEvent(a0)
        if not self.node:
            return

        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)

        font = QFont("Inter", 8)
        painter.setFont(font)
        metrics = QFontMetrics(font)
        node_color = QColor("#2d313a")
        pen_color = QColor("#a0a0a0")
        text_color = QColor("#d4d4d4")
        line_pen = QPen(pen_color, 1, Qt.PenStyle.SolidLine)

        parent_text = self.node.display_text
        parent_width = metrics.horizontalAdvance(parent_text) + 20
        parent_height = 30
        parent_x = (self.width() - parent_width) // 2
        parent_y = 10
        parent_rect = (parent_x, parent_y, parent_width, parent_height)

        painter.setBrush(node_color)
        painter.setPen(pen_color)
        painter.drawRoundedRect(*parent_rect, 5, 5)
        painter.setPen(text_color)
        painter.drawText(parent_rect[0], parent_rect[1], parent_rect[2], parent_rect[3], Qt.AlignmentFlag.AlignCenter, parent_text)

        if not self.node.children:
            return

        total_child_width = sum(metrics.horizontalAdvance(child.display_text) + 20 for child in self.node.children) + (len(self.node.children) - 1) * 10
        start_x = (self.width() - total_child_width) // 2

        child_y = 80
        current_x = start_x

        for child in self.node.children:
            child_text = child.display_text
            child_width = metrics.horizontalAdvance(child_text) + 20
            child_height = 30
            child_rect = (current_x, child_y, child_width, child_height)

            painter.setBrush(node_color)
            painter.setPen(pen_color)
            painter.drawRoundedRect(*child_rect, 5, 5)
            painter.setPen(text_color)
            painter.drawText(child_rect[0], child_rect[1], child_rect[2], child_rect[3], Qt.AlignmentFlag.AlignCenter, child_text)

            painter.setPen(line_pen)
            painter.drawLine(parent_x + parent_width // 2, parent_y + parent_height,
                                 current_x + child_width // 2, child_y)

            current_x += child_width + 10
