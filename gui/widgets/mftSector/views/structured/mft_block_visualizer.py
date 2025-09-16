from PyQt6.QtWidgets import QWidget
from PyQt6.QtCore import pyqtSignal, QRect, Qt
from PyQt6.QtGui import QPainter, QColor, QBrush, QPen, QFont

from logic.ntfs.models import MFTEntryLayoutDetail

class MFTBlockVisualizer(QWidget):
    block_hovered = pyqtSignal(str)

    COLOR_HEADER = QColor("#2d3a2d")
    COLOR_RESIDENT = QColor("#2d313a")
    COLOR_NON_RESIDENT = QColor("#3a2d2d")
    COLOR_FREE_SPACE_BG = QColor("#252526")
    COLOR_FREE_SPACE_BORDER = QColor("#888888")
    COLOR_BORDER = QColor("#3c3c3c")
    COLOR_HOVER_BORDER = QColor("#e5c07b")
    COLOR_TEXT = QColor("#d4d4d4")

    def __init__(self, parent=None):
        super().__init__(parent)
        self.layout_detail: MFTEntryLayoutDetail | None = None
        self._block_rects: dict[str, QRect] = {}
        self._last_hovered_id: str = "none"
        self.setMouseTracking(True)
        self.setFont(QFont("Inter", 8))

    def load_layout(self, layout_detail: MFTEntryLayoutDetail):
        self.layout_detail = layout_detail
        self.update()

    def _draw_block(self, painter: QPainter, rect: QRect, label: str, bg_color: QColor, border_color: QColor, is_hovered: bool, is_dashed: bool = False):
        painter.save()

        if is_hovered:
            pen = QPen(self.COLOR_HOVER_BORDER, 2)
        else:
            pen = QPen(border_color, 1)

        if is_dashed:
            pen.setStyle(Qt.PenStyle.DashLine)

        painter.setPen(pen)
        painter.setBrush(QBrush(bg_color))
        painter.drawRect(rect)

        if rect.height() > 14:
            painter.setPen(self.COLOR_TEXT)
            painter.drawText(rect, Qt.AlignmentFlag.AlignCenter, label)

        painter.restore()

    def paintEvent(self, a0):
        super().paintEvent(a0)
        if not self.layout_detail:
            return

        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)

        self._block_rects.clear()

        content_rect = self.contentsRect().adjusted(10, 10, -10, -10)
        total_height = content_rect.height()
        record_size = 1024

        current_y = content_rect.y()
        hover_id = self._last_hovered_id

        header_height = (40 / record_size) * total_height
        header_rect = QRect(content_rect.x(), int(current_y), content_rect.width(), int(header_height))
        self._block_rects["header"] = header_rect
        self._draw_block(painter, header_rect, "File Record Header", self.COLOR_HEADER, self.COLOR_BORDER, hover_id == "header")
        current_y += header_height

        for attr in self.layout_detail.attributes:
            attr_height = (attr.header.length / record_size) * total_height
            attr_rect = QRect(content_rect.x(), int(current_y), content_rect.width(), int(max(1, attr_height)))

            attr_id = f"attr_{attr.header.attr_id}"
            self._block_rects[attr_id] = attr_rect

            is_resident = not attr.header.resident_flag
            color = self.COLOR_RESIDENT if is_resident else self.COLOR_NON_RESIDENT

            self._draw_block(painter, attr_rect, attr.name, color, self.COLOR_BORDER, hover_id == attr_id)
            current_y += attr_height

        if self.layout_detail.free_space_size > 0:
            free_height = (self.layout_detail.free_space_size / record_size) * total_height
            free_rect = QRect(content_rect.x(), int(current_y), content_rect.width(), int(free_height))
            self._block_rects["free_space"] = free_rect
            self._draw_block(painter, free_rect, "Unused Space", self.COLOR_FREE_SPACE_BG, self.COLOR_FREE_SPACE_BORDER, hover_id == "free_space", is_dashed=True)

    def mouseMoveEvent(self, a0):
        assert a0 is not None
        pos = a0.pos()
        hovered_id = "none"
        for block_id, rect in self._block_rects.items():
            if rect.contains(pos):
                hovered_id = block_id
                break

        if self._last_hovered_id != hovered_id:
            self._last_hovered_id = hovered_id
            self.block_hovered.emit(hovered_id)
            self.update()

        super().mouseMoveEvent(a0)

    def leaveEvent(self, a0):
        if self._last_hovered_id != "none":
            self._last_hovered_id = "none"
            self.block_hovered.emit("none")
            self.update()
        super().leaveEvent(a0)
