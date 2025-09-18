# gui/widgets/mftSector/views/hex_view_page.py

from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel
from gui.widgets.common.hex_view import HexView
from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry, DataDetail

class DataHexView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setupUi()

    def setupUi(self):
        layout = QVBoxLayout(self)

        back_btn = QPushButton("← Back to MFT Table")
        back_btn.setObjectName("actionButton")

        back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        self.title_label = QLabel("Hex View")
        self.title_label.setObjectName("detailsTitle")

        self.hex_view_component = HexView()

        layout.addWidget(back_btn)
        layout.addWidget(self.title_label)
        layout.addWidget(self.hex_view_component, 1)

    def load_data(self, entry_data: MFTEntry, attr_detail: DataDetail):
        self.title_label.setText(f"Hex View for $DATA in MFT Entry {entry_data.entry_number}")

        self.hex_view_component.set_data(attr_detail.raw_bytes, {})
