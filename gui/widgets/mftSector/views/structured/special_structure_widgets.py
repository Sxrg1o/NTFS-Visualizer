from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel, QFrame, QFormLayout, QTableWidgetItem, QTableWidget, QHeaderView
from PyQt6.QtCore import Qt, pyqtSignal
from PyQt6.QtGui import QCursor
from logic.ntfs.models import AttributeLayoutDetail, DataRunDetail, AttributeListEntryDetail, EntryHeader
from typing import Callable, List, Any

class CollapsibleBlock(QFrame):
    hover_signal = pyqtSignal(bool, str)

    def __init__(self, identifier: str, parent=None):
        super().__init__(parent)
        self.identifier = identifier
        self.is_collapsible = True

        self.main_layout = QVBoxLayout(self)
        self.main_layout.setContentsMargins(0, 0, 0, 0)
        self.main_layout.setSpacing(0)

        self.header_btn = QPushButton()
        self.header_btn.setCheckable(True)
        self.header_btn.setChecked(True)
        self.header_btn.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.header_btn.setStyleSheet("text-align: left; padding: 10px;")

        self.content_frame = QFrame()
        self.content_layout = QFormLayout(self.content_frame)
        self.content_layout.setContentsMargins(15, 10, 15, 10)
        self.content_layout.setSpacing(8)
        self.content_layout.setLabelAlignment(Qt.AlignmentFlag.AlignLeft)
        self.content_layout.setFieldGrowthPolicy(QFormLayout.FieldGrowthPolicy.AllNonFixedFieldsGrow)
        self.content_frame.setStyleSheet("background-color: transparent; border-top: 1px solid #3c3c3c;")

        self.main_layout.addWidget(self.header_btn)
        self.main_layout.addWidget(self.content_frame)

        self.header_btn.toggled.connect(self.toggle_content)

        self.setMouseTracking(True)
        self.header_btn.setMouseTracking(True)

    def set_header_text(self, title: str, size: int):
        icon = "▼" if self.header_btn.isChecked() else "►"
        self.header_btn.setText(f"{icon} {title} ({size} bytes)")

    def toggle_content(self, checked):
        self.content_frame.setVisible(checked)
        current_text = self.header_btn.text().split(" ", 1)[1]
        icon = "▼" if checked else "►"
        self.header_btn.setText(f"{icon} {current_text}")

    def add_detail_row(self, label: str, value: str):
        label_widget = QLabel(label)
        value_widget = QLabel(str(value))
        value_widget.setWordWrap(True)
        value_widget.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.content_layout.addRow(label_widget, value_widget)

    def enterEvent(self, event):
        self.hover_signal.emit(True, self.identifier)
        super().enterEvent(event)

    def leaveEvent(self, a0):
        self.hover_signal.emit(False, self.identifier)
        super().leaveEvent(a0)

class MFTHeaderWidget(CollapsibleBlock):
    def __init__(self, header_data: EntryHeader, parent=None):
        super().__init__("header", parent)
        self.setObjectName("MFTHeaderBlock")
        size = 40
        self.set_header_text("File Record Header", size)

        self.add_detail_row("Signature:", str(getattr(header_data, 'signature', 'N/A')))
        self.add_detail_row("Allocated Size:", str(getattr(header_data, 'alloc_size', 'N/A')))
        self.add_detail_row("Used Size:", str(getattr(header_data, 'used_size', 'N/A')))
        self.add_detail_row("Flags:", str(getattr(header_data, 'flags', 'N/A')))
        self.add_detail_row("First Attribute Offset:", getattr(header_data, 'first_attr_off', 'N/A'))

class AttributeLayoutWidget(CollapsibleBlock):
    def __init__(self, attr_layout: AttributeLayoutDetail, parent=None):
        attr_id = f"attr_{attr_layout.header.attr_id}"
        super().__init__(attr_id, parent)

        is_resident = not attr_layout.header.resident_flag
        attr_type = attr_layout.name
        attr_size = attr_layout.header.length

        self.setToolTip(f"Attribute Type: {attr_type}")

        self.setObjectName("ResidentAttributeBlock" if is_resident else "NonResidentAttributeBlock")
        residency_text = "Resident" if is_resident else "Non-resident"
        self.set_header_text(f"{attr_type} ({residency_text})", attr_size)

        has_data_runs = attr_layout.special_data and isinstance(attr_layout.special_data[0], DataRunDetail)
        is_mappable = not is_resident and has_data_runs

        header_details = attr_layout.header
        self.add_detail_row("Type Code:", hex(getattr(header_details, 'type', 0)))
        self.add_detail_row("Length:", str(getattr(header_details, 'length', 'N/A')))
        self.add_detail_row("Attribute ID:", str(getattr(header_details, 'attr_id', 'N/A')))
        self.add_detail_row("Name Length:", str(getattr(header_details, 'name_length', 'N/A')))

        if attr_layout.special_data:
            self._setup_collapsible_panel(attr_layout.special_data)

    def _setup_collapsible_panel(self, data: list):
        if not data:
            return

        first_item = data[0]
        config = {}

        if isinstance(first_item, DataRunDetail):
            config = {
                "title": "Cluster Runlist",
                "headers": ["Fragment", "First Cluster Number", "Length", "Sparse"],
                "mapper": _map_datarun_to_row,
                "button_text": f"See cluster mapping ({len(data)} fragments)"
            }
        elif isinstance(first_item, AttributeListEntryDetail):
            config = {
                "title": "Attribute List Entries",
                "headers": ["Attribute Name", "MFT Reference", "Attribute ID"],
                "mapper": _map_attrlist_to_row,
                "button_text": f"See attribute list ({len(data)} entries)"
            }
        else:
            return

        self.cta_button = QPushButton(config["button_text"])
        self.cta_button.setObjectName("ctaButton")
        self.cta_button.setCheckable(True)
        self.cta_button.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.content_layout.addRow(self.cta_button)

        self.data_panel = SpecialDataPanel(
            title=config["title"],
            headers=config["headers"],
            data=data,
            row_mapper_fn=config["mapper"]
        )
        self.data_panel.setVisible(False)
        self.content_layout.addRow(self.data_panel)

        self.cta_button.toggled.connect(self.data_panel.setVisible)

class FreeSpaceWidget(QFrame):
    def __init__(self, size: int, parent=None):
        super().__init__(parent)
        self.setObjectName("FreeSpaceBlock")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 15, 15, 15)
        title = QLabel(f"Unused Free Space ({size} bytes)")
        title.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(title)

class DataClusterWidget(QFrame):
    def __init__(self, cluster_id: int, size: int, parent=None):
        super().__init__(parent)
        self.setObjectName("DataClusterBlock")
        self.cluster_id = cluster_id

        layout = QVBoxLayout(self)
        layout.setContentsMargins(10, 10, 10, 10)

        id_label = QLabel(f"$DATA Cluster {cluster_id}")
        id_label.setObjectName("blockTitle")

        size_label = QLabel(f"{size} bytes")
        size_label.setAlignment(Qt.AlignmentFlag.AlignRight)

        layout.addWidget(id_label)
        layout.addWidget(size_label)

class SpecialDataPanel(QWidget):
    def __init__(self, title: str, headers: List[str], data: List[Any],
                 row_mapper_fn: Callable[[int, Any], List[str]], parent=None):
        super().__init__(parent)
        self.setObjectName("SpecialDataPanel")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 10, 15, 10)

        title_label = QLabel(title)
        title_label.setObjectName("blockTitle")

        self.table = QTableWidget()
        self.table.setColumnCount(len(headers))
        self.table.setHorizontalHeaderLabels(headers)
        verticalHeader = self.table.verticalHeader()
        horizontalHeader = self.table.horizontalHeader()
        if verticalHeader:
            verticalHeader.setVisible(False)
            self.table.setEditTriggers(QTableWidget.EditTrigger.NoEditTriggers)
        if horizontalHeader:
            horizontalHeader.setSectionResizeMode(QHeaderView.ResizeMode.Stretch)

        self.table.setRowCount(len(data))
        for i, item in enumerate(data):
            row_data = row_mapper_fn(i, item)
            for j, cell_text in enumerate(row_data):
                self.table.setItem(i, j, QTableWidgetItem(cell_text))

        layout.addWidget(title_label)
        layout.addWidget(self.table)

# Helpers

def _map_datarun_to_row(index: int, run: DataRunDetail) -> List[str]:
    return [
        str(index + 1),
        str(run.cluster_offset),
        str(run.cluster_count),
        "Yes" if run.is_sparse else "No"
    ]

def _map_attrlist_to_row(index: int, entry: AttributeListEntryDetail) -> List[str]:
    return [
        entry.type_name,
        str(entry.mft_reference),
        str(entry.id)
    ]
