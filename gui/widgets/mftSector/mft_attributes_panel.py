from PyQt6.QtWidgets import QWidget, QVBoxLayout, QFrame, QLabel, QPushButton
from PyQt6.QtCore import pyqtSignal, Qt

class MFTAttributesPanel(QWidget):

    view_entry_structure_requested = pyqtSignal(dict)

    view_index_tree_requested = pyqtSignal(dict)

    view_attribute_detail_requested = pyqtSignal(dict, dict)

    view_data_hex_requested = pyqtSignal(dict, dict)

    def __init__(self, logic_handler, parent=None):
        super().__init__(parent)
        self.logic = logic_handler
        self.current_entry_data = None
        self.setupUi()

    def setupUi(self):
        self.setObjectName("detailsPanel")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 15, 15, 15)
        layout.setSpacing(10)

        header = QLabel("ATTRIBUTES")
        header.setObjectName("panelHeader")

        self.details_title = QLabel("Select an entry from the left")
        self.details_title.setObjectName("detailsTitle")
        self.details_title.setWordWrap(True)

        self.attributes_frame = QFrame()
        self.attributes_layout = QVBoxLayout(self.attributes_frame)
        self.attributes_layout.setContentsMargins(0,0,0,0)
        self.attributes_layout.setSpacing(8)

        self.view_entry_btn = self._create_action_button("View Entry Structure →")
        self.view_index_btn = self._create_action_button("View Index Tree Structure →")

        layout.addWidget(header)
        layout.addWidget(self.details_title)
        layout.addWidget(self.attributes_frame)
        layout.addStretch()
        layout.addWidget(self.view_entry_btn)
        layout.addWidget(self.view_index_btn)

        self.view_entry_btn.clicked.connect(self._on_view_entry_structure_clicked)
        self.view_index_btn.clicked.connect(self._on_view_index_tree_clicked)

        self.clear_details()

    def _create_action_button(self, text: str) -> QPushButton:
        button = QPushButton(text)
        button.setObjectName("actionButton")
        button.setCursor(Qt.CursorShape.PointingHandCursor)
        return button

    def display_for_entry(self, entry_data: dict):
        self.current_entry_data = entry_data
        self._clear_attribute_buttons()

        self.details_title.setText(f"Entry {entry_data['entry_number']}: {entry_data['file_name']}")

        has_index_attribute = False
        for attr in entry_data['attributes']:
            attr_type_upper = attr['type_name'].upper()

            if attr_type_upper in ("INDEX_ROOT", "INDEX_ALLOCATION"):
                has_index_attribute = True
                continue

            attr_text = f"{attr['type_name']}"
            if attr['is_non_resident']:
                attr_text += " (Non-resident)"

            attr_button = self._create_action_button(f"{attr_text} →")
            attr_button.setLayoutDirection(Qt.LayoutDirection.RightToLeft)

            attr_button.clicked.connect(
                lambda checked=False, current_attr=attr: self._on_attribute_button_clicked(current_attr)
            )
            self.attributes_layout.addWidget(attr_button)

        self.view_entry_btn.show()
        self.view_index_btn.setVisible(has_index_attribute)

    def clear_details(self):
        self.current_entry_data = None
        self._clear_attribute_buttons()
        self.details_title.setText("Select an entry from the left")
        self.view_entry_btn.hide()
        self.view_index_btn.hide()

    def _clear_attribute_buttons(self):
        while self.attributes_layout.count():
            child = self.attributes_layout.takeAt(0)
            assert child is not None
            widget = child.widget()
            if widget:
                widget.deleteLater()

    def _on_attribute_button_clicked(self, attr_data: dict):
        if self.current_entry_data is None:
            return

        attr_type = attr_data.get('type_name', '').upper()
        if attr_type == "DATA":
            self.view_data_hex_requested.emit(self.current_entry_data, attr_data)
        else:
            self.view_attribute_detail_requested.emit(self.current_entry_data, attr_data)

    def _on_view_entry_structure_clicked(self):
        if self.current_entry_data:
            self.view_entry_structure_requested.emit(self.current_entry_data)

    def _on_view_index_tree_clicked(self):
        if self.current_entry_data:
            self.view_index_tree_requested.emit(self.current_entry_data)
