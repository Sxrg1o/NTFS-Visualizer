from PyQt6.QtWidgets import (QWidget, QHBoxLayout, QScrollArea, QVBoxLayout,
                             QPushButton, QLabel, QLineEdit, QFrame, QStyle)
from PyQt6.QtGui import QColor, QPainter, QIcon
from .cluster_map import ClusterMapView
from .stats_panel import StatisticsPanel
from .cluster_detail import ClusterDetailDialog
import math
from .cluster_map import ClusterStatusType
from PyQt6.QtCore import Qt, QSize

class DataAreaTab(QWidget):

    def __init__(self, logic_handler):
        super().__init__()
        self.logic = logic_handler
        self.total_clusters = 0
        self.total_pages = 0
        self.current_page = 0
        self.clusters_per_page = 0
        self.icons = {}
        self.setupUi()

    def setupUi(self):
        main_layout = QHBoxLayout(self)

        left_panel_layout = QVBoxLayout()

        pagination_controls = self.create_pagination_controls()
        left_panel_layout.addWidget(pagination_controls)
        left_panel_layout.setSpacing(15)

        legend = self.create_legend()
        left_panel_layout.addWidget(legend)

        scroll_area = QScrollArea()
        scroll_area.setWidgetResizable(True)
        scroll_area.setObjectName("clusterScrollArea")

        self.cluster_map_view = ClusterMapView()
        scroll_area.setWidget(self.cluster_map_view)

        left_panel_layout.addWidget(scroll_area, 1)

        self.status_bar = QLabel("Hover over a cluster for details")
        self.status_bar.setObjectName("statusBar")
        left_panel_layout.addWidget(self.status_bar)

        main_layout.addLayout(left_panel_layout, 1)

        self.stats_panel = StatisticsPanel()
        main_layout.addWidget(self.stats_panel)

        self.cluster_map_view.cluster_clicked.connect(self.show_cluster_detail)
        self.cluster_map_view.cluster_hovered.connect(
            lambda num: self.status_bar.setText(f"Cluster: {num:,}")
        )

    def create_pagination_controls(self) -> QWidget:
        container = QFrame()
        container.setObjectName("paginationControls")
        layout = QHBoxLayout(container)
        layout.setContentsMargins(5, 5, 5, 5)

        style = self.style()
        icon_color_active = QColor("#d4d4d4")
        icon_color_disabled = QColor("#6c6c6c")
        assert style is not None

        icon_first = style.standardIcon(QStyle.StandardPixmap.SP_MediaSkipBackward)
        self.icons['first_active'] = self.recolor_icon(icon_first, icon_color_active)
        self.icons['first_disabled'] = self.recolor_icon(icon_first, icon_color_disabled)
        self.first_page_btn = QPushButton()

        icon_prev = style.standardIcon(QStyle.StandardPixmap.SP_MediaSeekBackward)
        self.icons['prev_active'] = self.recolor_icon(icon_prev, icon_color_active)
        self.icons['prev_disabled'] = self.recolor_icon(icon_prev, icon_color_disabled)
        self.prev_page_btn = QPushButton()

        self.page_input = QLineEdit("1")
        self.page_input.setFixedWidth(70)
        self.page_label = QLabel("/ 1")

        icon_next = style.standardIcon(QStyle.StandardPixmap.SP_MediaSeekForward)
        self.icons['next_active'] = self.recolor_icon(icon_next, icon_color_active)
        self.icons['next_disabled'] = self.recolor_icon(icon_next, icon_color_disabled)
        self.next_page_btn = QPushButton()

        icon_last = style.standardIcon(QStyle.StandardPixmap.SP_MediaSkipForward)
        self.icons['last_active'] = self.recolor_icon(icon_last, icon_color_active)
        self.icons['last_disabled'] = self.recolor_icon(icon_last, icon_color_disabled)
        self.last_page_btn = QPushButton()

        self.first_page_btn.clicked.connect(lambda: self.go_to_page(0))
        self.prev_page_btn.clicked.connect(lambda: self.go_to_page(self.current_page - 1))
        self.next_page_btn.clicked.connect(lambda: self.go_to_page(self.current_page + 1))
        self.last_page_btn.clicked.connect(lambda: self.go_to_page(self.total_pages - 1))
        self.page_input.returnPressed.connect(self.go_to_page_from_input)

        layout.addWidget(self.first_page_btn)
        layout.addWidget(self.prev_page_btn)
        layout.addWidget(self.page_input)
        layout.addWidget(self.page_label)
        layout.addWidget(self.next_page_btn)
        layout.addWidget(self.last_page_btn)
        layout.addStretch()

        return container

    def load_initial_data(self):
        pagination_info = self.logic.get_pagination_info()
        if not pagination_info:
            self.page_label.setText("/ Error")
            return

        self.total_clusters = pagination_info['total_clusters']
        self.clusters_per_page = pagination_info['clusters_per_page']
        self.cluster_size = pagination_info['cluster_size']
        self.total_size = pagination_info['total_size']
        self.cluster_size_bytes = pagination_info['cluster_size_bytes']

        if self.total_clusters > 0 and self.clusters_per_page > 0:
            self.total_pages = math.ceil(self.total_clusters / self.clusters_per_page)
        else:
            self.total_pages = 1

        self.page_label.setText(f"/ {self.total_pages:,}")

        self.stats_panel.update_total_stats({
            "total_clusters": f"{self.total_clusters:,}",
            "cluster_size": pagination_info.get("cluster_size", "N/A"),
            "total_size": pagination_info.get("total_size", "N/A")
        })

        self.go_to_page(0)

    def go_to_page(self, page_num: int):
        if not (0 <= page_num < self.total_pages):
            return

        self.current_page = page_num
        self.page_input.setText(str(page_num + 1))

        is_not_first_page = page_num > 0
        self.first_page_btn.setEnabled(is_not_first_page)
        self.first_page_btn.setIcon(self.icons['first_active'] if is_not_first_page else self.icons['first_disabled'])

        self.prev_page_btn.setEnabled(is_not_first_page)
        self.prev_page_btn.setIcon(self.icons['prev_active'] if is_not_first_page else self.icons['prev_disabled'])

        is_not_last_page = page_num < self.total_pages - 1
        self.next_page_btn.setEnabled(is_not_last_page)
        self.next_page_btn.setIcon(self.icons['next_active'] if is_not_last_page else self.icons['next_disabled'])

        self.last_page_btn.setEnabled(is_not_last_page)
        self.last_page_btn.setIcon(self.icons['last_active'] if is_not_last_page else self.icons['last_disabled'])

        page_data = self.logic.get_data_for_chunk(page_num, self.cluster_size_bytes)

        self.stats_panel.update_page_stats(page_data["stats"])

        start_cluster = self.current_page * self.clusters_per_page
        self.cluster_map_view.display_chunk(start_cluster, page_data["statuses"])

    def go_to_page_from_input(self):
        try:
            page_num = int(self.page_input.text()) - 1
            self.go_to_page(page_num)
        except ValueError:
            self.page_input.setText(str(self.current_page + 1))

    def show_cluster_detail(self, cluster_number: int):
        raw_bytes = self.logic.get_raw_cluster_bytes(cluster_number)
        dialog = ClusterDetailDialog(cluster_number, self)
        dialog.set_data(raw_bytes)
        dialog.exec()

    def create_legend(self) -> QWidget:
        container = QWidget()
        layout = QHBoxLayout(container)
        layout.setContentsMargins(5, 0, 5, 0)
        layout.setSpacing(15)
        layout.setAlignment(Qt.AlignmentFlag.AlignCenter)

        colors = ClusterMapView.STATUS_COLORS
        statuses = { "Used": colors[ClusterStatusType.USED], "Free": colors[ClusterStatusType.FREE], "Bad": colors[ClusterStatusType.BAD]}

        for name, color in statuses.items():
            color_box = QFrame()
            color_box.setFixedSize(14, 14)
            color_box.setStyleSheet(f"background-color: {color.name()}; border-radius: 3px;")

            label = QLabel(name)

            layout.addWidget(color_box)
            layout.addWidget(label)

        return container

    @staticmethod
    def recolor_icon(icon: QIcon, color: QColor) -> QIcon:
        pixmap = icon.pixmap(QSize(24, 24))
        painter = QPainter(pixmap)
        painter.setCompositionMode(QPainter.CompositionMode.CompositionMode_SourceIn)
        painter.fillRect(pixmap.rect(), color)
        painter.end()
        return QIcon(pixmap)
