from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QLabel, QStackedWidget,
                             QPushButton, QHBoxLayout, QSpacerItem, QSizePolicy, QGridLayout, QFrame)
from PyQt6.QtCore import Qt
from datetime import datetime, timedelta

from gui.utils.signals import app_signals

from logic.ntfs.models import FileNameAttr, MFTEntry, StandardInfoAttr, AttributeDetail, AttributeSummary
from gui.widgets.common.hex_view import HexView

class ValueLabel(QLabel):
    def __init__(self, text, parent=None):
        super().__init__(text, parent)
        self.setObjectName("valueLabel")
        self.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)

class StructuredAttributeView(QFrame):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setupUi()

    def setupUi(self):
        self.setObjectName("structuredAttributeView")
        self._layout = QVBoxLayout(self)
        self._layout.setContentsMargins(10, 10, 10, 10)
        self._layout.setSpacing(15)
        self._layout.setAlignment(Qt.AlignmentFlag.AlignTop)
        self.setLayout(self._layout)

    def update_view(self, content: AttributeDetail | None, entry_data: MFTEntry | None) -> bool:
        while self._layout.count():
            child = self._layout.takeAt(0)
            if child:
                widget = child.widget()
                if widget:
                    widget.deleteLater()

        if not content or not entry_data:
            self._layout.addWidget(QLabel("No attribute data to display."))
            return False

        self._build_main_header(content.summary, entry_data)

        renderers = {
            StandardInfoAttr: self._render_standard_information,
            FileNameAttr: self._render_filename
        }
        content_type = type(content.attr)
        renderer = renderers.get(content_type)

        if renderer:
            self._build_attribute_header(content.summary)
            renderer(content.attr)
            return True
        else:
            self._layout.addWidget(QLabel(f"Structured view for {content_type.__name__} not implemented."))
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

    def _render_filename(self, data: FileNameAttr):
        grid = self._create_section_card("Attribute Content")

        headers = ["Field", "Value", "Description"]
        for col, header_text in enumerate(headers):
            header_label = QLabel(header_text)
            header_label.setObjectName("gridHeader")
            grid.addWidget(header_label, 0, col)

        line = QFrame()
        line.setFrameShape(QFrame.Shape.HLine)
        line.setObjectName("gridSeparator")
        grid.addWidget(line, 1, 0, 1, 3)

        rows = [
            ("Creation Time", self._format_windows_timestamp(data.creation_time), "File creation timestamp"),
            ("Modified Time", self._format_windows_timestamp(data.modified_time), "Last write timestamp"),
            ("MFT Modified Time", self._format_windows_timestamp(data.mft_modified_time), "MFT entry update timestamp"),
            ("Access Time", self._format_windows_timestamp(data.accessed_time), "Last access timestamp"),
            ("Attributes Flags", f"0x{data.flags:02X} (ARCHIVE)", "File system flags"),
            ("Allocated Size", self._format_bytes(data.alloc_size), "Size allocated on disk"),
            ("Real Size", self._format_bytes(data.real_size), "Actual file size")
        ]

        for i, (field, value, desc) in enumerate(rows, start=2):
            grid.addWidget(QLabel(field), i, 0)
            grid.addWidget(ValueLabel(str(value)), i, 1)

            desc_label = QLabel(desc)
            desc_label.setObjectName("descriptionLabel")
            grid.addWidget(desc_label, i, 2)

        grid.setColumnStretch(2, 1)

    def _render_standard_information(self, data: StandardInfoAttr):
        grid = self._create_section_card("Attribute Content ($STANDARD_INFORMATION)")
        grid.addWidget(QLabel("Renderer not fully implemented in this example."), 0, 0, 1, 2)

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
        self.view_stack.addWidget(self.structured_view)
        self.view_stack.addWidget(self.hex_view)

        main_layout.addLayout(top_bar_layout)
        main_layout.addWidget(self.view_stack, 1)
        self.setLayout(main_layout)

    def load_data(self, entry_data: MFTEntry, attribute_data: dict):
        parsed_content = attribute_data.get('content')
        raw_data = attribute_data.get('raw_data', b'')

        has_structured_view = self.structured_view.update_view(parsed_content, entry_data)
        self.hex_view.set_data(raw_data, {})

        self.toggle_view_button.setEnabled(has_structured_view)
        if has_structured_view:
            self.view_stack.setCurrentWidget(self.structured_view)
            self.toggle_view_button.setChecked(False)
            self.toggle_view_button.setText("View Raw")
        else:
            self.view_stack.setCurrentWidget(self.hex_view)
            self.toggle_view_button.setChecked(True)
            self.toggle_view_button.setText("View Raw")

    def toggle_view(self):
        if self.toggle_view_button.isChecked():
            self.view_stack.setCurrentWidget(self.hex_view)
            self.toggle_view_button.setText("View Structured")
        else:
            self.view_stack.setCurrentWidget(self.structured_view)
            self.toggle_view_button.setText("View Raw")

    def clear_views(self):
        self.structured_view.update_view(None, None)
        self.hex_view.set_data(b'', {})
        self.toggle_view_button.setEnabled(False)
        self.toggle_view_button.setChecked(False)
        self.toggle_view_button.setText("View Raw")
