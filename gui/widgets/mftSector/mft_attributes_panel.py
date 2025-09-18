from PyQt6.QtWidgets import QWidget, QVBoxLayout, QFrame, QLabel, QPushButton, QLayout
from PyQt6.QtCore import Qt

from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry, AttributeSummary, DataDetail

class MFTAttributesPanel(QWidget):

    def __init__(self, logic_handler, parent=None):
        super().__init__(parent)
        self.logic = logic_handler
        self.current_entry_data: MFTEntry | None = None
        self.setupUi()

        app_signals.mft_entry_selected.connect(self.display_for_entry)
        app_signals.mft_selection_cleared.connect(self.clear_details)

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
        self.attributes_layout.setContentsMargins(0, 0, 0, 0)
        self.attributes_layout.setSpacing(8)

        self.index_actions_frame = QFrame()
        self.index_actions_layout = QVBoxLayout(self.index_actions_frame)
        self.index_actions_layout.setContentsMargins(0, 10, 0, 0)
        self.index_actions_layout.setSpacing(8)

        self.view_entry_btn = self._create_action_button("View Entry Structure →")

        layout.addWidget(header)
        layout.addWidget(self.details_title)
        layout.addWidget(self.attributes_frame)
        layout.addStretch()
        layout.addWidget(self.view_entry_btn)
        layout.addWidget(self.index_actions_frame)

        self.view_entry_btn.clicked.connect(self._on_view_entry_structure_clicked)

        self.clear_details()

    def _create_action_button(self, text: str) -> QPushButton:
        button = QPushButton(text)
        button.setObjectName("actionButton")
        button.setCursor(Qt.CursorShape.PointingHandCursor)
        return button

    def display_for_entry(self, entry_data: MFTEntry):
        self.current_entry_data = entry_data
        self.clear_details(keep_title=True)
        self.details_title.setText(f"Entry {entry_data.entry_number}: {entry_data.file_name}")

        for attr_summary in entry_data.attributes:
            if "INDEX_ROOT" in attr_summary.type_name.upper():
                index_name = attr_summary.custom_name or ""
                display_name = index_name or "Default"

                btn_text = f"View Index Tree ({display_name}) →"
                index_button = self._create_action_button(btn_text)

                index_button.clicked.connect(
                    lambda checked=False, name=index_name: self._on_view_specific_index_tree_clicked(name)
                )
                self.index_actions_layout.addWidget(index_button)
                continue

            attr_text = f"{attr_summary.type_name}"
            if attr_summary.custom_name:
                attr_text += f" ({attr_summary.custom_name})"
            if attr_summary.is_non_resident:
                attr_text += " (Non-resident)"

            attr_button = self._create_action_button(f"{attr_text} →")
            attr_button.clicked.connect(
                lambda checked=False, current_attr=attr_summary: self._on_attribute_button_clicked(current_attr)
            )
            self.attributes_layout.addWidget(attr_button)

        self.view_entry_btn.show()

    def clear_details(self, keep_title=False):
        if not keep_title:
            self.current_entry_data = None
            self.details_title.setText("Select an entry from the left")

        self._clear_layout(self.attributes_layout)
        self._clear_layout(self.index_actions_layout)

        self.view_entry_btn.hide()

    def _clear_layout(self, layout: QLayout):
        while layout.count():
            child = layout.takeAt(0)
            if child:
                widget = child.widget()
                if widget:
                    widget.deleteLater()

    def _clear_attribute_buttons(self):
        while self.attributes_layout.count():
            child = self.attributes_layout.takeAt(0)
            assert child is not None
            widget = child.widget()
            if widget:
                widget.deleteLater()

    def _on_attribute_button_clicked(self, attr_summary: AttributeSummary):
        if self.current_entry_data is None:
            return

        attribute_detail = self.logic.get_parsed_attribute_detail(
            self.current_entry_data.entry_number,
            attr_summary
        )

        if attribute_detail is None:
            print(f"Error: No se pudieron cargar los detalles para {attr_summary.type_name}")
            return

        if isinstance(attribute_detail, DataDetail):
            app_signals.view_mft_data_hex_requested.emit(self.current_entry_data, attribute_detail)
        else:
            app_signals.view_mft_attribute_detail_requested.emit(self.current_entry_data, attribute_detail)

    def _on_view_entry_structure_clicked(self):
        if self.current_entry_data is None: return

        layout_dto = self.logic.get_mft_entry_layout(self.current_entry_data.entry_number)

        if layout_dto:
            app_signals.view_entry_structure_requested.emit(self.current_entry_data, layout_dto)

    def _on_view_index_tree_clicked(self):
        if self.current_entry_data is None: return

        index_tree_dto = self.logic.get_index_tree_for_entry(self.current_entry_data.entry_number, "")

        if index_tree_dto:
            app_signals.view_index_tree_requested.emit(self.current_entry_data, index_tree_dto)

    def _on_view_specific_index_tree_clicked(self, index_name: str):
        if self.current_entry_data is None:
            return

        index_tree_dto = self.logic.get_index_tree_for_entry(
            self.current_entry_data.entry_number,
            index_name
        )

        if index_tree_dto:
            app_signals.view_index_tree_requested.emit(self.current_entry_data, index_tree_dto)
        else:
            print(f"Error: No se pudo cargar el árbol de índice '{index_name}'")
