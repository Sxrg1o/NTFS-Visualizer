from PyQt6.QtWidgets import QDialog, QVBoxLayout
from ..common.hex_view import HexView

class ClusterDetailDialog(QDialog):
    def __init__(self, cluster_number: int, parent=None):
        super().__init__(parent)
        self.setWindowTitle(f"Cluster #{cluster_number} - Raw Data")
        self.setMinimumSize(800, 600)
        self.setLayout(QVBoxLayout())
        self.hex_view = HexView()
        layout = self.layout()
        assert layout is not None
        layout.addWidget(self.hex_view)

    def set_data(self, byte_data: bytes):
        self.hex_view.set_data(byte_data, {})
