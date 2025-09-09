from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel
from PyQt6.QtCore import pyqtSignal
from gui.widgets.common.hex_view import HexView

class DataHexView(QWidget):
    back_requested = pyqtSignal()

    def __init__(self, logic_handler, parent=None):
        super().__init__(parent)
        self.logic = logic_handler
        self.setupUi()

    def setupUi(self):
        layout = QVBoxLayout(self)

        back_btn = QPushButton("← Regresar a la tabla MFT")
        back_btn.setObjectName("actionButton")
        back_btn.clicked.connect(self.back_requested.emit)

        self.title_label = QLabel("Hex View")
        self.title_label.setObjectName("detailsTitle")

        self.hex_view_component = HexView()

        layout.addWidget(back_btn)
        layout.addWidget(self.title_label)
        layout.addWidget(self.hex_view_component, 1)

    def load_data(self, entry_data: dict, attr_data: dict):
        entry_num = entry_data.get('entry_number', 'N/A')
        attr_name = attr_data.get('type_name', 'Attribute')
        self.title_label.setText(f"Hex View for {attr_name} in MFT Entry {entry_num}")

        try:
            raw_bytes = self.logic.get_raw_attribute_bytes(
                entry_data['entry_number'],
                attr_data['type_code'],
                attr_data.get('attr_id', 0)
            )
            self.hex_view_component.set_data(raw_bytes, {})

        except Exception as e:
            print(f"Error al cargar los bytes del atributo para el HexView: {e}")
            self.hex_view_component.set_data(b'', {})
