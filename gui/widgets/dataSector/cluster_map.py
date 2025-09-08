from PyQt6.QtWidgets import QWidget, QToolTip
from PyQt6.QtGui import QPainter, QColor, QMouseEvent
from PyQt6.QtCore import Qt, pyqtSignal

class ClusterStatusType:
    FREE = 0
    USED = 1
    BAD = 2

class ClusterMapView(QWidget):
    cluster_clicked = pyqtSignal(int)
    cluster_hovered = pyqtSignal(int)

    STATUS_COLORS = {
        ClusterStatusType.FREE: QColor("#A2E691"),
        ClusterStatusType.USED: QColor("#4FC1FF"),
        ClusterStatusType.BAD: QColor("#E88388"),
    }

    SQUARE_SIZE = 16
    SQUARE_SPACING = 6
    NUM_COLS = 32

    def __init__(self, parent=None):
        super().__init__(parent)
        self.start_cluster = 0
        self.statuses_to_draw = []
        self.setMouseTracking(True)
        self.setMinimumHeight( (self.SQUARE_SIZE + self.SQUARE_SPACING) * 32 )

    def display_chunk(self, start_cluster: int, statuses: list):
        self.start_cluster = start_cluster
        self.statuses_to_draw = statuses
        self.update()

    def paintEvent(self, a0):
        painter = QPainter(self)

        for i, status in enumerate(self.statuses_to_draw):
            row, col = divmod(i, self.NUM_COLS)

            x = col * (self.SQUARE_SIZE + self.SQUARE_SPACING)
            y = row * (self.SQUARE_SIZE + self.SQUARE_SPACING)

            painter.setBrush(self.STATUS_COLORS.get(status, QColor("white")))
            painter.setPen(Qt.PenStyle.NoPen)
            painter.drawRect(x, y, self.SQUARE_SIZE, self.SQUARE_SIZE)

    def _get_cluster_from_pos(self, pos) -> int:
        col = pos.x() // (self.SQUARE_SIZE + self.SQUARE_SPACING)
        row = pos.y() // (self.SQUARE_SIZE + self.SQUARE_SPACING)

        if not (0 <= col < self.NUM_COLS):
            return -1

        local_cluster_index = row * self.NUM_COLS + col

        if 0 <= local_cluster_index < len(self.statuses_to_draw):
            return self.start_cluster + local_cluster_index
        return -1

    def mousePressEvent(self, a0: QMouseEvent | None):
        if a0 is None:
            return
        cluster_num = self._get_cluster_from_pos(a0.pos())
        if cluster_num != -1:
            self.cluster_clicked.emit(cluster_num)

    def mouseMoveEvent(self, a0: QMouseEvent | None):
        if a0 is None:
            return
        cluster_num = self._get_cluster_from_pos(a0.pos())
        if cluster_num != -1:
            self.cluster_hovered.emit(cluster_num)
            QToolTip.showText(a0.globalPosition().toPoint(), f"Cluster: {cluster_num:,}", self)
        else:
            QToolTip.hideText()
