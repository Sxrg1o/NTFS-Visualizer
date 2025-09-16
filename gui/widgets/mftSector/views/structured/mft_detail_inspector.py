from PyQt6.QtWidgets import QWidget, QVBoxLayout, QScrollArea, QLabel
from PyQt6.QtCore import Qt, pyqtSlot
from .special_structure_widgets import MFTHeaderWidget, AttributeLayoutWidget, FreeSpaceWidget
from logic.ntfs.models import MFTEntryLayoutDetail

class MFTDetailInspector(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setupUi()
        self._block_widgets: dict[str, QWidget] = {}

    def setupUi(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(10)

        self.scroll_area = QScrollArea()
        self.scroll_area.setWidgetResizable(True)
        self.scroll_area.setObjectName("structureScrollArea")

        self.content_widget = QWidget()
        self.content_layout = QVBoxLayout(self.content_widget)
        self.content_layout.setContentsMargins(5, 5, 5, 5)
        self.content_layout.setSpacing(12)
        self.content_layout.setAlignment(Qt.AlignmentFlag.AlignTop)

        self.scroll_area.setWidget(self.content_widget)
        layout.addWidget(self.scroll_area, 1)

    def _populate_structure(self):
        self._clear_layout()
        self._block_widgets.clear()

        if not self.layout_detail:
            placeholder = QLabel("No se pudo cargar la estructura de la entrada.")
            self.content_layout.addWidget(placeholder)
            return

        header_widget = MFTHeaderWidget(self.layout_detail.header)
        self.content_layout.addWidget(header_widget)
        self._block_widgets["header"] = header_widget

        for attr_layout in self.layout_detail.attributes:
            attr_widget = AttributeLayoutWidget(attr_layout)
            self.content_layout.addWidget(attr_widget)
            attr_id = f"attr_{attr_layout.header.attr_id}"
            self._block_widgets[attr_id] = attr_widget

        if self.layout_detail.free_space_size > 0:
            free_space_widget = FreeSpaceWidget(self.layout_detail.free_space_size)
            self.content_layout.addWidget(free_space_widget)
            self._block_widgets["free_space"] = free_space_widget

    def load_details(self, layout_detail: MFTEntryLayoutDetail):
        self.layout_detail = layout_detail
        self._populate_structure()

    def _clear_layout(self):
        while self.content_layout.count():
            child = self.content_layout.takeAt(0)
            assert child is not None
            widget = child.widget()
            if widget:
                widget.deleteLater()

    @pyqtSlot(str)
    def highlight_and_scroll_to_block(self, block_id: str):
        for widget in self._block_widgets.values():
            widget.setProperty("highlighted", False)
            style = self.style()
            if style:
                style.unpolish(widget)
                style.polish(widget)

        target_widget = self._block_widgets.get(block_id)
        if target_widget:
            target_widget.setProperty("highlighted", True)
            self.scroll_area.ensureWidgetVisible(target_widget, 50, 50)
