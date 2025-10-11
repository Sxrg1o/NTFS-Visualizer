from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel, QFrame, QFormLayout, QTableWidgetItem, QTableWidget, QHeaderView, QSizePolicy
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
        # Fix this (move logic and delete hardcoded value)
        size = 40
        self.set_header_text("File Record Header", size)
        signature_bytes = header_data.signature.to_bytes(4, byteorder='little')
        signature_string = signature_bytes.decode('ascii')

        self.add_detail_row("Signature:", signature_string)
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

class SpecialDataPanel(QWidget):
    def __init__(self, title: str, headers: List[str], data: List[Any],
                 row_mapper_fn: Callable[[int, Any], List[str]], parent=None):
        super().__init__(parent)
        self.setObjectName("SpecialDataPanel")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)

        title_label = QLabel(title)
        title_label.setObjectName("blockTitle")

        self.table = QTableWidget()
        self.table.setObjectName("specialDataTable")
        self.table.setColumnCount(len(headers))
        self.table.setHorizontalHeaderLabels(headers)
        verticalHeader = self.table.verticalHeader()
        horizontalHeader = self.table.horizontalHeader()
        if verticalHeader:
            verticalHeader.setVisible(True)
            self.table.setEditTriggers(QTableWidget.EditTrigger.NoEditTriggers)
        if horizontalHeader:
            horizontalHeader.setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)

            horizontalHeader.setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
            horizontalHeader.setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)
            horizontalHeader.setSectionResizeMode(3, QHeaderView.ResizeMode.ResizeToContents)

        self.table.setRowCount(len(data))
        for i, item in enumerate(data):
            row_data = row_mapper_fn(i, item)
            for j, cell_text in enumerate(row_data):
                table_item = QTableWidgetItem(cell_text)
                table_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)
                self.table.setItem(i, j, table_item)

        header_height = horizontalHeader.height() if horizontalHeader else 0
        content_height = sum(self.table.rowHeight(i) for i in range(len(data)))
        total_needed_height = content_height + header_height + 20

        row_sample_height = self.table.rowHeight(0) if len(data) > 0 else 70
        max_height = (20 * row_sample_height) + header_height

        self.table.setMaximumHeight(min(total_needed_height, max_height))
        self.table.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Maximum)

        layout.addWidget(title_label)
        layout.addWidget(self.table)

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
