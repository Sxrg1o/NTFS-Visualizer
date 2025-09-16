from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel, QScrollArea, QFrame, QHBoxLayout
from PyQt6.QtCore import Qt

from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry, MFTEntryLayoutDetail, DataRunDetail
from .special_structure_widgets import MFTHeaderWidget, AttributeLayoutWidget, DataClusterWidget, FreeSpaceWidget

class StructuredEntryView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.entry_data: MFTEntry | None = None
        self.layout_detail: MFTEntryLayoutDetail | None = None
        self.cluster_widgets = {}
        self.setupUi()

    def setupUi(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 15, 15, 15)
        layout.setSpacing(10)

        top_bar_layout = QVBoxLayout()
        self.back_btn = QPushButton("← Regresar a la tabla MFT")
        self.back_btn.setObjectName("actionButton")
        self.back_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        self.title_label = QLabel("Estructura de la Entrada MFT")
        self.title_label.setObjectName("detailsTitle")

        top_bar_layout.addWidget(self.back_btn)
        top_bar_layout.addWidget(self.title_label)
        layout.addLayout(top_bar_layout)

        scroll_area = QScrollArea()
        scroll_area.setWidgetResizable(True)
        scroll_area.setObjectName("structureScrollArea")

        self.content_widget = QWidget()
        self.content_layout = QVBoxLayout(self.content_widget)
        self.content_layout.setContentsMargins(5, 5, 5, 5)
        self.content_layout.setSpacing(12)
        self.content_layout.setAlignment(Qt.AlignmentFlag.AlignTop)

        scroll_area.setWidget(self.content_widget)
        self.clusters_container = QWidget()
        self.clusters_layout = QHBoxLayout(self.clusters_container)
        self.clusters_layout.setContentsMargins(5, 10, 5, 5)
        self.clusters_layout.setSpacing(10)
        self.clusters_layout.setAlignment(Qt.AlignmentFlag.AlignLeft)

        layout.addWidget(self.clusters_container)
        layout.addWidget(scroll_area, 1)

    def load_data(self, entry_data: MFTEntry, layout_detail: MFTEntryLayoutDetail):
        self.entry_data = entry_data
        self.layout_detail = layout_detail

        self.title_label.setText(f"Estructura de la Entrada MFT {entry_data.entry_number}: {entry_data.file_name}")
        self._populate_structure()

    def _clear_layout(self):
        while self.content_layout.count():
            child = self.content_layout.takeAt(0)
            if child.widget():
                child.widget().deleteLater()
        while self.clusters_layout.count():
            child = self.clusters_layout.takeAt(0)
            if child.widget():
                child.widget().deleteLater()
        self.cluster_widgets.clear()

    def _populate_structure(self):
        self._clear_layout()

        if not self.layout_detail:
            placeholder = QLabel("No se pudo cargar la estructura de la entrada.")
            self.content_layout.addWidget(placeholder)
            return

        header_widget = MFTHeaderWidget(self.layout_detail.header)
        self.content_layout.addWidget(header_widget)

        for attr_layout in self.layout_detail.attributes:
            attr_widget = AttributeLayoutWidget(attr_layout)
            self.content_layout.addWidget(attr_widget)

            is_data_attribute = "DATA" in attr_layout.name.upper()
            is_non_resident = not attr_layout.header.resident_flag

            if is_data_attribute and is_non_resident:
                runlist_id = f"attr_{attr_layout.header.attr_id}"
                self.cluster_widgets[runlist_id] = []

                if attr_layout.special_data and isinstance(attr_layout.special_data[0], DataRunDetail):
                    clusters = attr_layout.special_data
                    for i, run in enumerate(clusters):
                        size_in_bytes = run.cluster_count * 4096
                        cluster_widget = DataClusterWidget(run.cluster_offset, size_in_bytes)
                        self.clusters_layout.addWidget(cluster_widget)
                        self.cluster_widgets[runlist_id].append(cluster_widget)

                attr_widget.hover_signal.connect(self.handle_hover)

        if self.layout_detail.free_space_size > 0:
            free_space_widget = FreeSpaceWidget(self.layout_detail.free_space_size)
            self.content_layout.addWidget(free_space_widget)

        self.clusters_container.setVisible(any(self.cluster_widgets.values()))

    def handle_hover(self, is_hovering, identifier):
        if identifier in self.cluster_widgets:
            for widget in self.cluster_widgets[identifier]:
                widget.setProperty("highlighted", is_hovering)
                widget.style().unpolish(widget)
                widget.style().polish(widget)
