from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel
from PyQt6.QtCore import pyqtSignal, Qt

class StructuredEntryView(QWidget):
    back_requested = pyqtSignal()

    def __init__(self, logic_handler, parent=None):
        super().__init__(parent)
        self.logic = logic_handler

        layout = QVBoxLayout(self)
        back_btn = QPushButton("← Regresar a la tabla MFT")
        back_btn.setObjectName("actionButton")
        back_btn.clicked.connect(self.back_requested.emit)

        title_label = QLabel("MFT Entry Structure View")
        title_label.setObjectName("detailsTitle")

        placeholder = QLabel("Aquí irá la visualización gráfica de la estructura de la entrada MFT.")
        placeholder.setAlignment(Qt.AlignmentFlag.AlignCenter)

        layout.addWidget(back_btn)
        layout.addWidget(title_label)
        layout.addWidget(placeholder, 1)

    def load_data(self, entry_data: dict):
        """hola"""
