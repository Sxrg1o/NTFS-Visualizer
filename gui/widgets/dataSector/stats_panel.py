from PyQt6.QtWidgets import QWidget, QVBoxLayout, QFrame, QLabel, QFormLayout
from PyQt6.QtCore import Qt
from gui.utils.format import format_bytes
from logic.ntfs.models import DataAreaInfo, ClusterChunk

class StatisticsPanel(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("statsPanel")
        self.setFixedWidth(300)
        self.labels = {}
        self.setupUi()

    def setupUi(self):
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(15, 15, 15, 15)
        main_layout.setSpacing(20)

        stats_header = QLabel("DATA AREA STATISTICS")
        stats_header.setObjectName("statsHeader")
        main_layout.addWidget(stats_header)

        stats_frame = QFrame()
        stats_layout = QFormLayout(stats_frame)
        stats_layout.setRowWrapPolicy(QFormLayout.RowWrapPolicy.WrapAllRows)
        stats_layout.setLabelAlignment(Qt.AlignmentFlag.AlignLeft)

        self.labels['total_clusters'] = QLabel("N/A")
        self.labels['used_clusters'] = QLabel("N/A")
        self.labels['free_clusters'] = QLabel("N/A")
        self.labels['bad_clusters'] = QLabel("N/A")

        stats_layout.addRow("Total Clusters:", self.labels['total_clusters'])
        stats_layout.addRow("Used (page):", self.labels['used_clusters'])
        stats_layout.addRow("Free (page):", self.labels['free_clusters'])
        stats_layout.addRow("Bad (page):", self.labels['bad_clusters'])

        main_layout.addWidget(stats_frame)

        info_header = QLabel("CLUSTER INFORMATION")
        info_header.setObjectName("statsHeader")
        main_layout.addWidget(info_header)

        info_frame = QFrame()
        info_layout = QFormLayout(info_frame)
        info_layout.setRowWrapPolicy(QFormLayout.RowWrapPolicy.WrapAllRows)
        info_layout.setLabelAlignment(Qt.AlignmentFlag.AlignLeft)

        self.labels['cluster_size'] = QLabel("N/A")
        self.labels['total_size'] = QLabel("N/A")
        self.labels['used_space'] = QLabel("N/A")
        self.labels['free_space'] = QLabel("N/A")

        info_layout.addRow("Cluster Size:", self.labels['cluster_size'])
        info_layout.addRow("Total Size:", self.labels['total_size'])
        info_layout.addRow("Used Space (page):", self.labels['used_space'])
        info_layout.addRow("Free Space (page):", self.labels['free_space'])

        main_layout.addWidget(info_frame)
        main_layout.addStretch()

    def update_stats(self, global_info: DataAreaInfo, page_chunk: ClusterChunk | None = None):

        self.labels['total_clusters'].setText(f"{global_info.total_clusters:,}")
        self.labels['cluster_size'].setText(format_bytes(global_info.cluster_size_bytes))
        self.labels['total_size'].setText(format_bytes(global_info.total_size_bytes))

        if page_chunk:
            used_space = page_chunk.used_clusters * global_info.cluster_size_bytes
            free_space = page_chunk.free_clusters * global_info.cluster_size_bytes

            self.labels['used_clusters'].setText(f"{page_chunk.used_clusters:,}")
            self.labels['free_clusters'].setText(f"{page_chunk.free_clusters:,}")
            self.labels['bad_clusters'].setText(f"{page_chunk.bad_clusters:,}")
            self.labels['used_space'].setText(format_bytes(used_space))
            self.labels['free_space'].setText(format_bytes(free_space))
        else:
            self.labels['used_clusters'].setText("N/A")
            self.labels['free_clusters'].setText("N/A")
            self.labels['bad_clusters'].setText("N/A")
            self.labels['used_space'].setText("N/A")
            self.labels['free_space'].setText("N/A")
