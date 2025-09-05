from PyQt6.QtWidgets import (QWidget, QHBoxLayout, QScrollArea, QVBoxLayout,
                             QPushButton, QLabel, QLineEdit, QFrame)
from .cluster_map import ClusterMapView
from .stats_panel import StatisticsPanel
from .cluster_detail import ClusterDetailDialog
import math

class DataAreaTab(QWidget):
    CLUSTERS_PER_PAGE = 1024

    def __init__(self, logic_handler):
        super().__init__()
        self.logic = logic_handler
        self.total_clusters = 0
        self.total_pages = 0
        self.current_page = 0
        self.setupUi()

    def setupUi(self):
        main_layout = QHBoxLayout(self)

        left_panel_layout = QVBoxLayout()

        pagination_controls = self.create_pagination_controls()
        left_panel_layout.addWidget(pagination_controls)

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

        self.first_page_btn = QPushButton("<<")
        self.prev_page_btn = QPushButton("<")
        self.page_input = QLineEdit("1")
        self.page_input.setFixedWidth(60)
        self.page_label = QLabel("/ 1")
        self.next_page_btn = QPushButton(">")
        self.last_page_btn = QPushButton(">>")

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
        stats = self.logic.get_volume_statistics()
        self.stats_panel.update_data(stats)

        total_clusters_str = stats.get("total_clusters", "0").replace(",", "")
        self.total_clusters = int(total_clusters_str) if total_clusters_str.isdigit() else 0

        if self.total_clusters > 0:
            self.total_pages = math.ceil(self.total_clusters / self.CLUSTERS_PER_PAGE)
        else:
            self.total_pages = 1

        self.page_label.setText(f"/ {self.total_pages:,}")
        self.go_to_page(0)

    def go_to_page(self, page_num: int):
        if not (0 <= page_num < self.total_pages):
            return

        self.current_page = page_num
        self.page_input.setText(str(page_num + 1))

        self.first_page_btn.setEnabled(page_num > 0)
        self.prev_page_btn.setEnabled(page_num > 0)
        self.next_page_btn.setEnabled(page_num < self.total_pages - 1)
        self.last_page_btn.setEnabled(page_num < self.total_pages - 1)

        start_cluster = self.current_page * self.CLUSTERS_PER_PAGE

        statuses = self.logic.get_cluster_statuses(start_cluster)
        self.cluster_map_view.display_chunk(start_cluster, statuses)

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
