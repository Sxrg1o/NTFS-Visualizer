from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel
from PyQt6.QtCore import Qt

from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry

class StructuredEntryView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setupUi()

    def setupUi(self):

        layout = QVBoxLayout(self)
        back_btn = QPushButton("← Regresar a la tabla MFT")
        back_btn.setObjectName("actionButton")
        back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        title_label = QLabel("MFT Entry Structure View")
        title_label.setObjectName("detailsTitle")

        placeholder = QLabel("Aquí irá la visualización gráfica de la estructura de la entrada MFT.")
        placeholder.setAlignment(Qt.AlignmentFlag.AlignCenter)

        layout.addWidget(back_btn)
        layout.addWidget(title_label)
        layout.addWidget(placeholder, 1)

    def load_data(self, entry_data: MFTEntry):
        """hola"""
