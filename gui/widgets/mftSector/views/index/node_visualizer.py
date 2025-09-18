from PyQt6.QtWidgets import QWidget, QSizePolicy
from PyQt6.QtGui import QPainter, QColor, QPen, QFont, QFontMetrics
from PyQt6.QtCore import Qt, QSize
from logic.ntfs.models import IndexTreeDisplayNode

class NodeVisualizerWidget(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.node: IndexTreeDisplayNode | None = None
        self.setSizePolicy(QSizePolicy.Policy.MinimumExpanding, QSizePolicy.Policy.MinimumExpanding)
        self._cached_size_hint = QSize(200, 120)

    def set_node_data(self, node: IndexTreeDisplayNode | None):
        self.node = node
        self._cached_size_hint = self._calculate_required_size()
        self.updateGeometry()
        self.update()

    def _calculate_required_size(self) -> QSize:
        if not self.node:
            return QSize(200, 120)

        font = QFont("Inter", 8)
        metrics = QFontMetrics(font)
        parent_height = 30
        child_height = 30
        vertical_gap = 10
        horizontal_gap = 15
        top_margin = 10
        bottom_margin = 20
        side_margin = 20
        parent_child_spacing = 30

        max_left_width = 0
        max_right_width = 0

        if self.node.children:
            for i, child in enumerate(self.node.children):
                child_width = metrics.horizontalAdvance(child.display_text) + 20
                if i % 2 == 0:
                    max_left_width = max(max_left_width, child_width)
                else:
                    max_right_width = max(max_right_width, child_width)

        children_total_width = max_left_width + max_right_width + (horizontal_gap * 2)
        parent_width = metrics.horizontalAdvance(self.node.display_text) + 20
        total_width = max(parent_width, children_total_width) + (side_margin * 2)
        total_height = top_margin + parent_height + parent_child_spacing

        if self.node.children:
            num_rows = (len(self.node.children) + 1) // 2
            children_height = num_rows * (child_height + vertical_gap)
            if num_rows > 0:
                children_height -= vertical_gap
            total_height += children_height

        total_height += bottom_margin

        return QSize(total_width, total_height)

    def sizeHint(self) -> QSize:
        return self._cached_size_hint

    def minimumSizeHint(self) -> QSize:
        return self.sizeHint()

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
        painter.drawText(*parent_rect, Qt.AlignmentFlag.AlignCenter, parent_text)

        if not self.node.children:
            return

        spine_x = self.width() // 2
        parent_exit_y = parent_y + parent_height
        horizontal_gap = 15
        vertical_gap = 10
        current_y = parent_exit_y + 30

        spine_end_y = current_y

        for i, child in enumerate(self.node.children):
            child_text = child.display_text
            child_width = metrics.horizontalAdvance(child_text) + 20
            child_height = 30
            child_y = current_y

            if i % 2 == 0:
                child_x = spine_x - horizontal_gap - child_width
                painter.setPen(line_pen)
                painter.drawLine(spine_x, child_y + child_height // 2,
                                 child_x + child_width, child_y + child_height // 2)
            else:
                child_x = spine_x + horizontal_gap
                painter.setPen(line_pen)
                painter.drawLine(spine_x, child_y + child_height // 2,
                                 child_x, child_y + child_height // 2)
                current_y += child_height + vertical_gap

            child_rect = (child_x, child_y, child_width, child_height)
            painter.setBrush(node_color)
            painter.setPen(pen_color)
            painter.drawRoundedRect(*child_rect, 5, 5)
            painter.setPen(text_color)
            painter.drawText(*child_rect, Qt.AlignmentFlag.AlignCenter, child_text)

            spine_end_y = child_y + child_height // 2

        painter.setPen(line_pen)
        painter.drawLine(spine_x, parent_exit_y, spine_x, spine_end_y)
