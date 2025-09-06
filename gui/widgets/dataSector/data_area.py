from PyQt6.QtWidgets import (QWidget, QHBoxLayout, QScrollArea, QVBoxLayout,
                             QPushButton, QLabel, QLineEdit, QFrame, QStackedWidget)
from gui.widgets.common.loading_screen import LoadingScreen
from .cluster_map import ClusterMapView
from .stats_panel import StatisticsPanel
from .cluster_detail import ClusterDetailDialog
import math
from utils.threading import ThreadPoolManager

class DataAreaTab(QWidget):
    CLUSTERS_PER_PAGE = 512

    def __init__(self, logic_handler):
        super().__init__()
        self.logic = logic_handler
        self.total_clusters = 0
        self.total_pages = 0
        self.current_page = 0
        self.setupUi()
        self.thread_manager = ThreadPoolManager.instance()
        self.load_initial_data()

    def setupUi(self):
        main_layout = QHBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        self.stacked_widget = QStackedWidget()
        main_layout.addWidget(self.stacked_widget)

        self.loading_screen = LoadingScreen()
        self.loading_screen.set_title("Calculating Cluster Statistics...")
        self.loading_screen.set_subtitle("This might take a moment.")
        self.stacked_widget.addWidget(self.loading_screen)

        content_widget = QWidget()
        content_layout = QHBoxLayout(content_widget)

        left_panel_layout = QVBoxLayout()
        pagination_controls = self.create_pagination_controls()
        left_panel_layout.addWidget(pagination_controls)

        scroll_area = QScrollArea()
        scroll_area.setWidgetResizable(True)
        self.cluster_map_view = ClusterMapView()
        scroll_area.setWidget(self.cluster_map_view)
        left_panel_layout.addWidget(scroll_area, 1)

        self.status_bar = QLabel("Hover over a cluster for details")
        left_panel_layout.addWidget(self.status_bar)

        content_layout.addLayout(left_panel_layout, 1)

        self.stats_panel = StatisticsPanel()
        content_layout.addWidget(self.stats_panel)

        self.stacked_widget.addWidget(content_widget)

        self.cluster_map_view.cluster_clicked.connect(self.show_cluster_detail)
        self.cluster_map_view.cluster_hovered.connect(
            lambda num: self.status_bar.setText(f"Cluster: {num:,}")
        )

        self.stacked_widget.setCurrentWidget(self.loading_screen)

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
        self.stacked_widget.setCurrentWidget(self.loading_screen)

        worker = ThreadPoolManager.instance().submit_task(
            self.logic.get_volume_statistics
        )
        worker.signals.result.connect(self.on_stats_calculation_finished)
        worker.signals.error.connect(self.on_calculation_error)

    def on_stats_calculation_finished(self, stats):
        self.stats_panel.update_data(stats)

        total_clusters_str = stats.get("total_clusters", "0").replace(",", "")
        self.total_clusters = int(total_clusters_str) if total_clusters_str.isdigit() else 0

        if self.total_clusters > 0:
            self.total_pages = math.ceil(self.total_clusters / self.CLUSTERS_PER_PAGE)
        else:
            self.total_pages = 1
        self.page_label.setText(f"/ {self.total_pages:,}")

        self.go_to_page(0)

        self.stacked_widget.setCurrentIndex(1)

    def on_calculation_error(self, error_tuple):
        print("ERROR en el hilo de cálculo:", error_tuple[1])
        self.loading_screen.set_title("Error!")
        self.loading_screen.set_subtitle(f"Could not calculate statistics: {error_tuple[1]}")

    def go_to_page(self, page_num: int):
        if not (0 <= page_num < self.total_pages):
            return

        self.current_page = page_num
        self.page_input.setText(str(page_num + 1))

        self.first_page_btn.setEnabled(page_num > 0)
        self.prev_page_btn.setEnabled(page_num > 0)
        self.next_page_btn.setEnabled(page_num < self.total_pages - 1)
        self.last_page_btn.setEnabled(page_num < self.total_pages - 1)

        statuses = self.logic.get_cluster_statuses(self.current_page)

        start_cluster = self.current_page * self.CLUSTERS_PER_PAGE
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
