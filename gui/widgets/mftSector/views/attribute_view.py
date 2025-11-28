from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QLabel, QStackedWidget, QTableWidget, QTableWidgetItem, QHeaderView,
                             QPushButton, QHBoxLayout, QSpacerItem, QSizePolicy, QGridLayout, QFrame, QAbstractItemView)
from PyQt6.QtCore import Qt, pyqtSignal
from datetime import datetime, timedelta

from gui.utils.signals import app_signals

from logic.ntfs.models import FileNameAttr, MFTEntry, StandardInfoAttr, AttributeDetail, AttributeSummary, UnparsedAttribute
from gui.widgets.common.hex_view import HexView

class ValueLabel(QLabel):
    def __init__(self, text, parent=None):
        super().__init__(text, parent)
        self.setObjectName("valueLabel")
        self.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)

class StructuredAttributeView(QFrame):
    field_selected = pyqtSignal(int, int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.current_content = None
        self.setupUi()

    def setupUi(self):
        self.setObjectName("structuredAttributeView")
        self._layout = QVBoxLayout(self)
        self._layout.setContentsMargins(10, 10, 10, 10)
        self._layout.setSpacing(15)
        self._layout.setAlignment(Qt.AlignmentFlag.AlignTop)
        self.setLayout(self._layout)

    def clear_view(self):
        while self._layout.count():
            child = self._layout.takeAt(0)
            if child:
                widget = child.widget()
                if widget:
                    widget.deleteLater()
        self.current_content = None

    def update_view(self, content: AttributeDetail | None, entry_data: MFTEntry | None) -> bool:
        self.clear_view()

        if not content or not entry_data:
            self._layout.addWidget(QLabel("No attribute data to display."))
            return False

        self.current_content = content.attr
        self._build_main_header(content.summary, entry_data)

        if isinstance(content.attr, (StandardInfoAttr, FileNameAttr)):
            self._build_attribute_header(content.summary)
            self._render_attribute_content(content.attr)
            return True
        else:
            self._layout.addWidget(QLabel(f"Structured view for {type(content.attr).__name__} not implemented."))
            return False

    @staticmethod
    def _format_windows_timestamp(timestamp: int) -> str:
        if timestamp == 0:
            return "Not set"
        epoch_as_filetime = 116444736000000000
        microseconds = (timestamp - epoch_as_filetime) // 10
        dt_object = datetime(1970, 1, 1) + timedelta(microseconds=microseconds)
        return dt_object.strftime("%Y-%m-%d %H:%M:%S")

    @staticmethod
    def _format_bytes(size: int) -> str:
        return f"{size:,} bytes"

    def _build_main_header(self, summary: AttributeSummary, entry: MFTEntry):
        header_widget = QWidget()
        header_layout = QVBoxLayout(header_widget)
        header_layout.setContentsMargins(10,10,10,10)
        header_widget.setObjectName("attrHeaderCard")

        title_label = QLabel(f"Attribute: {summary.type_name}")
        title_label.setObjectName("viewTitle")

        subtitle_label = QLabel(f"MFT Entry: {entry.entry_number} ({entry.file_name})")
        subtitle_label.setObjectName("viewSubtitle")

        header_layout.addWidget(title_label)
        header_layout.addWidget(subtitle_label)
        self._layout.addWidget(header_widget)

    def _create_section_card(self, title: str) -> QGridLayout:
        card_frame = QFrame()
        card_frame.setObjectName("sectionCard")
        card_layout = QVBoxLayout(card_frame)
        card_layout.setSpacing(8)

        title_label = QLabel(title)
        title_label.setObjectName("sectionTitle")
        card_layout.addWidget(title_label)

        grid_layout = QGridLayout()
        grid_layout.setColumnStretch(1, 1)
        grid_layout.setColumnStretch(3, 1)
        grid_layout.setHorizontalSpacing(20)
        grid_layout.setVerticalSpacing(5)

        card_layout.addLayout(grid_layout)
        self._layout.addWidget(card_frame)
        return grid_layout

    def _build_attribute_header(self, summary: AttributeSummary):
        grid = self._create_section_card("Attribute Header Information")

        fields = {
            (0, 0): "Type Code:",
            (0, 2): "Resident:",
            (1, 0): "Length:",
            (1, 2): "Name Length:",
            (2, 0): "Flags:"
        }

        for pos, text in fields.items():
            grid.addWidget(QLabel(text), pos[0], pos[1])

        grid.addWidget(ValueLabel(f"0x{summary.type_code:02X} ({summary.type_name})"), 0, 1)
        grid.addWidget(ValueLabel("Yes" if not summary.is_non_resident else "No"), 0, 3)
        grid.addWidget(ValueLabel(self._format_bytes(summary.length)), 1, 1)
        grid.addWidget(ValueLabel(self._format_bytes(summary.name_length)), 1, 3)
        grid.addWidget(ValueLabel(f"0x{summary.flags:02X}"), 2, 1)

    def _create_content_table(self) -> QTableWidget:
        table = QTableWidget()
        table.setObjectName("contentTableView")
        table.setColumnCount(4)
        table.setHorizontalHeaderLabels(["Field", "Value", "Description", "Byte Range"])
        table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        table.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)
        table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        table.setFocusPolicy(Qt.FocusPolicy.NoFocus)

        verticalHeader = table.verticalHeader()
        assert verticalHeader is not None
        verticalHeader.setVisible(False)
        table.setShowGrid(False)

        header = table.horizontalHeader()
        if header:
            header.setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
            header.setSectionResizeMode(1, QHeaderView.ResizeMode.ResizeToContents)
            header.setSectionResizeMode(2, QHeaderView.ResizeMode.Stretch)
            header.setSectionResizeMode(3, QHeaderView.ResizeMode.ResizeToContents)

        table.itemClicked.connect(self._on_field_clicked)

        return table

    def _render_attribute_content(self, data: StandardInfoAttr | FileNameAttr):
        card_frame = QFrame(); card_frame.setObjectName("sectionCard"); card_layout = QVBoxLayout(card_frame)
        title_label = QLabel("Attribute Content"); title_label.setObjectName("sectionTitle"); card_layout.addWidget(title_label)

        table = self._create_content_table()
        table.setRowCount(len(data.fields))

        for row, field in enumerate(data.fields):
            value_str = str(field.value)
            if "time" in field.name.lower(): value_str = self._format_windows_timestamp(int(field.value))
            elif "size" in field.name.lower(): value_str = self._format_bytes(int(field.value))
            elif "flags" in field.name.lower() or "perms" in field.name.lower(): value_str = f"0x{field.value:04X}"

            name_item = QTableWidgetItem(field.name)
            desc_item = QTableWidgetItem(field.description)
            value_item = QTableWidgetItem(value_str)
            range_str = f"{field.offset} - {field.offset + field.size - 1}" if field.size > 1 else str(field.offset)
            range_item = QTableWidgetItem(range_str)

            desc_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter);
            range_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)

            table.setItem(row, 0, name_item)
            table.setItem(row, 1, value_item)
            table.setItem(row, 2, desc_item)
            table.setItem(row, 3, range_item)

        card_layout.addWidget(table)
        self._layout.addWidget(card_frame)

    def _on_field_clicked(self, item: QTableWidgetItem):
        row = item.row()
        current_content = self.current_content
        if current_content and not isinstance(current_content, UnparsedAttribute) and 0 <= row < len(current_content.fields):
            field = current_content.fields[row]
            self.field_selected.emit(field.offset, field.size)

class AttributeView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setupUi()

    def setupUi(self):
        self.setObjectName("attributeView")

        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(10, 10, 10, 10)
        main_layout.setSpacing(5)

        top_bar_layout = QHBoxLayout()
        back_btn = QPushButton("← Back to MFT Table")
        back_btn.setObjectName("actionButton")
        back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        self.toggle_view_button = QPushButton("View Raw")
        self.toggle_view_button.setCheckable(True)
        self.toggle_view_button.clicked.connect(self.toggle_view)
        self.toggle_view_button.setEnabled(False)

        top_bar_layout.addWidget(back_btn)
        top_bar_layout.addSpacerItem(QSpacerItem(40, 20, QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Minimum))
        top_bar_layout.addWidget(self.toggle_view_button)

        self.view_stack = QStackedWidget(self)
        self.structured_view = StructuredAttributeView(self)
        self.hex_view = HexView(self)

        self.structured_view.field_selected.connect(self._on_field_selection)

        self.view_stack.addWidget(self.structured_view)
        self.view_stack.addWidget(self.hex_view)

        main_layout.addLayout(top_bar_layout)
        main_layout.addWidget(self.view_stack, 1)
        self.setLayout(main_layout)

    def load_data(self, entry_data: MFTEntry, attribute_data: dict, data_fetcher=None):
        parsed_content = attribute_data.get('content')
        raw_data = attribute_data.get('raw_data', b'')
        total_size = attribute_data.get('total_size', len(raw_data))

        color_map = self._create_color_map(parsed_content)

        has_structured_view = self.structured_view.update_view(parsed_content, entry_data)

        self.toggle_view_button.setEnabled(True)
        if data_fetcher:
            self.hex_view.load_data_paginated(data_fetcher, total_size, color_map)
        else:
            self.hex_view.set_data(raw_data, color_map)
        if has_structured_view:
            self.view_stack.setCurrentWidget(self.structured_view)
            self.toggle_view_button.setChecked(False)
            self.toggle_view_button.setText("View Raw")
        else:
            self.view_stack.setCurrentWidget(self.hex_view)
            self.toggle_view_button.setChecked(True)
            self.toggle_view_button.setText("View Raw")
            self.toggle_view_button.setEnabled(False)

    def toggle_view(self):
        if self.toggle_view_button.isChecked():
            self.view_stack.setCurrentWidget(self.hex_view)
            self.toggle_view_button.setText("View Structured")
        else:
            self.view_stack.setCurrentWidget(self.structured_view)
            self.toggle_view_button.setText("View Raw")

    def clear_views(self):
        self.structured_view.clear_view()
        self.hex_view.set_data(b'', {})
        self.toggle_view_button.setEnabled(False)
        self.toggle_view_button.setChecked(False)
        self.toggle_view_button.setText("View Raw")

    def _on_field_selection(self, offset: int, size: int):
        self.hex_view.highlight_range(offset, size)
        self.view_stack.setCurrentWidget(self.hex_view)
        self.toggle_view_button.setChecked(True)
        self.toggle_view_button.setText("View Structured")

    def _create_color_map(self, content: AttributeDetail | None) -> dict:
        if not content or not hasattr(content.attr, 'fields'):
            return {}

        color_map = {}
        available_colors = [key for key in HexView.COLOR_PALETTE if key.startswith('color_')]
        num_colors = len(available_colors)

        if num_colors == 0:
            return {}

        if not isinstance(content.attr, UnparsedAttribute):
            for i, field in enumerate(content.attr.fields):
                color_key = available_colors[i % num_colors]
                for byte_pos in range(field.offset, field.offset + field.size):
                    color_map[byte_pos] = color_key

        return color_map
