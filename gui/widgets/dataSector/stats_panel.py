from PyQt6.QtWidgets import QWidget, QVBoxLayout, QFrame, QLabel, QFormLayout
from PyQt6.QtCore import Qt

class StatisticsPanel(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("statsPanel")
        self.setFixedWidth(300)
        self.setupUi()

    def setupUi(self):
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(15, 15, 15, 15)
        main_layout.setSpacing(20)

        stats_header = QLabel("DATA AREA STATISTICS")
        stats_header.setObjectName("statsHeader")
        main_layout.addWidget(stats_header)

        stats_frame = QFrame()
        self.stats_layout = QFormLayout(stats_frame)
        self.stats_layout.setRowWrapPolicy(QFormLayout.RowWrapPolicy.WrapAllRows)
        self.stats_layout.setLabelAlignment(Qt.AlignmentFlag.AlignLeft)
        main_layout.addWidget(stats_frame)

        info_header = QLabel("CLUSTER INFORMATION")
        info_header.setObjectName("statsHeader")
        main_layout.addWidget(info_header)

        info_frame = QFrame()
        self.info_layout = QFormLayout(info_frame)
        self.info_layout.setRowWrapPolicy(QFormLayout.RowWrapPolicy.WrapAllRows)
        self.info_layout.setLabelAlignment(Qt.AlignmentFlag.AlignLeft)
        main_layout.addWidget(info_frame)

        main_layout.addStretch()

    def update_data(self, stats: dict):
        while self.stats_layout.count(): self.stats_layout.takeAt(0).widget().deleteLater()
        while self.info_layout.count(): self.info_layout.takeAt(0).widget().deleteLater()

        self.stats_layout.addRow("Total Clusters:", QLabel(stats.get("total_clusters", "N/A")))
        self.stats_layout.addRow("Used Clusters:", QLabel(stats.get("used_clusters", "N/A")))
        self.stats_layout.addRow("Free Clusters:", QLabel(stats.get("free_clusters", "N/A")))
        self.stats_layout.addRow("Bad Clusters:", QLabel(stats.get("bad_clusters", "N/A")))

        self.info_layout.addRow("Cluster Size:", QLabel(stats.get("cluster_size", "N/A")))
        self.info_layout.addRow("Total Size:", QLabel(stats.get("total_size", "N/A")))
        self.info_layout.addRow("Used Space:", QLabel(stats.get("used_space", "N/A")))
        self.info_layout.addRow("Free Space:", QLabel(stats.get("free_space", "N/A")))
