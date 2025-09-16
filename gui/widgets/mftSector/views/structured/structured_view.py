from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel, QSplitter
from PyQt6.QtCore import Qt

from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry, MFTEntryLayoutDetail
from .mft_block_visualizer import MFTBlockVisualizer
from .mft_detail_inspector import MFTDetailInspector

class SplitMFTView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.entry_data: MFTEntry | None = None
        self.layout_detail: MFTEntryLayoutDetail | None = None

        self.setupUi()

    def setupUi(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 15, 15, 15)
        layout.setSpacing(10)

        top_bar_layout = QVBoxLayout()
        self.back_btn = QPushButton("← Back to MFT Table")
        self.back_btn.setObjectName("actionButton")
        self.back_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        self.title_label = QLabel("MFT Entry Structure")
        self.title_label.setObjectName("detailsTitle")

        top_bar_layout.addWidget(self.back_btn)
        top_bar_layout.addWidget(self.title_label)
        layout.addLayout(top_bar_layout)

        splitter = QSplitter(Qt.Orientation.Horizontal, self)

        self.visualizer = MFTBlockVisualizer()

        self.inspector = MFTDetailInspector()

        splitter.addWidget(self.visualizer)
        splitter.addWidget(self.inspector)

        splitter.setSizes([250, 750])
        splitter.setStretchFactor(1, 1)

        layout.addWidget(splitter, 1)

        self.visualizer.block_hovered.connect(self.inspector.highlight_and_scroll_to_block)

    def load_data(self, entry_data: MFTEntry, layout_detail: MFTEntryLayoutDetail):
        self.entry_data = entry_data
        self.layout_detail = layout_detail

        self.title_label.setText(f"MFT Entry Structure {entry_data.entry_number}: {entry_data.file_name}")

        self.visualizer.load_layout(layout_detail)
        self.inspector.load_details(layout_detail)
