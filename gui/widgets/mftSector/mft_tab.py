from PyQt6.QtWidgets import QWidget, QHBoxLayout, QSplitter, QStackedWidget
from PyQt6.QtCore import Qt
from .mft_entries_panel import MFTEntriesPanel
from .mft_attributes_panel import MFTAttributesPanel
from gui.widgets.mftSector.views.hex_view_page import DataHexView
from gui.widgets.mftSector.views.structured_view import StructuredEntryView
from gui.widgets.mftSector.views.attribute_view import AttributeView
from gui.widgets.mftSector.views.index_view import IndexTreeView

class MFTTab(QWidget):
    def __init__(self, logic_handler):
        super().__init__()
        self.logic = logic_handler
        self.setupUi()
        self.load_initial_data()

    def setupUi(self):
        main_layout = QHBoxLayout(self)
        self.stacked_widget = QStackedWidget()

        main_view = QSplitter(Qt.Orientation.Horizontal)
        self.entries_panel = MFTEntriesPanel(self.logic)
        self.attributes_panel = MFTAttributesPanel(self.logic)
        main_view.addWidget(self.entries_panel)
        main_view.addWidget(self.attributes_panel)
        main_view.setSizes([600, 400])
        self.stacked_widget.addWidget(main_view)

        self.hex_view_page = DataHexView(self.logic)
        self.structured_entry_view = StructuredEntryView(self.logic)
        self.attribute_detail_view = AttributeView(self.logic)
        self.index_tree_view = IndexTreeView(self.logic)

        self.stacked_widget.addWidget(self.hex_view_page)
        self.stacked_widget.addWidget(self.structured_entry_view)
        self.stacked_widget.addWidget(self.attribute_detail_view)
        self.stacked_widget.addWidget(self.index_tree_view)

        main_layout.addWidget(self.stacked_widget)

        self.entries_panel.entry_selected.connect(self.attributes_panel.display_for_entry)
        self.entries_panel.selection_cleared.connect(self.attributes_panel.clear_details)

        self.attributes_panel.view_data_hex_requested.connect(self._show_data_hex_view)
        self.attributes_panel.view_entry_structure_requested.connect(self._show_entry_structure_view)
        self.attributes_panel.view_attribute_detail_requested.connect(self._show_attribute_detail_view)
        self.attributes_panel.view_index_tree_requested.connect(self._show_index_tree_view)

        self.hex_view_page.back_requested.connect(self._show_main_view)
        self.structured_entry_view.back_requested.connect(self._show_main_view)
        self.attribute_detail_view.back_requested.connect(self._show_main_view)
        self.index_tree_view.back_requested.connect(self._show_main_view)

    def load_initial_data(self):
        self.entries_panel.load_initial_data()

    def _show_data_hex_view(self, entry_data: dict, attr_data: dict):
        self.hex_view_page.load_data(entry_data, attr_data)
        self.stacked_widget.setCurrentWidget(self.hex_view_page)

    def _show_entry_structure_view(self, entry_data: dict):
        self.structured_entry_view.load_data(entry_data)
        self.stacked_widget.setCurrentWidget(self.structured_entry_view)

    def _show_attribute_detail_view(self, entry_data: dict, attr_data: dict):
        self.attribute_detail_view.load_data(entry_data, attr_data)
        self.stacked_widget.setCurrentWidget(self.attribute_detail_view)

    def _show_index_tree_view(self, entry_data: dict):
        self.index_tree_view.load_data(entry_data)
        self.stacked_widget.setCurrentWidget(self.index_tree_view)

    def _show_main_view(self):
        self.stacked_widget.setCurrentIndex(0)
