import typing
from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QLabel, QStackedWidget,
                               QPushButton, QHBoxLayout, QSpacerItem, QSizePolicy, QGridLayout, QFrame)
from PyQt6.QtCore import Qt

from gui.utils.signals import app_signals

from logic.ntfs.models import FileNameAttr, MFTEntry, StandardInfoAttr, AttributeDetail, AttributeSummary
from gui.widgets.common.hex_view import HexView

class StructuredAttributeView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._layout = QVBoxLayout(self)
        self._layout.setContentsMargins(0, 0, 0, 0)
        self._layout.setSpacing(15)
        self._layout.setAlignment(Qt.AlignmentFlag.AlignTop)
        self.setLayout(self._layout)

        self.entry_data: MFTEntry | None = None
        self.content_data: AttributeDetail | None = None

    def update_view(self, content: AttributeDetail | None, entry_data: MFTEntry | None):
        while self._layout.count():
            child = self._layout.takeAt(0)
            if child:
                widget = child.widget()
                if widget:
                    widget.deleteLater()

        self.entry_data = entry_data
        self.content_data = content

        if not content or not entry_data:
            self._layout.addWidget(QLabel("No attribute data to display."))
            return False

        self._build_main_header(content.summary, entry_data)
        self._build_attribute_header(content.summary)

        renderers = {
            StandardInfoAttr: self._render_standard_information,
            FileNameAttr: self._render_filename
        }

        content_type = type(content.attr)
        renderer = renderers.get(content_type)

        if renderer:
            renderer(content.attr)
            return True
        else:
            return False

    def _build_main_header(self, summary: AttributeSummary, entry: MFTEntry):
        title_label = QLabel(f"Attribute: {summary.type_name}")
        title_label.setObjectName("viewTitle")

        subtitle_label = QLabel(f"MFT Entry: {entry.entry_number} ({entry.file_name})")
        subtitle_label.setObjectName("viewSubtitle")

        self._layout.addWidget(title_label)
        self._layout.addWidget(subtitle_label)

    def _create_section_widget(self, title: str) -> typing.Tuple[QWidget, QGridLayout]:
        container = QWidget()
        container_layout = QVBoxLayout(container)
        container_layout.setContentsMargins(0, 0, 0, 0)
        container_layout.setSpacing(5)

        title_label = QLabel(title)
        title_label.setObjectName("sectionTitle")
        container_layout.addWidget(title_label)

        line = QFrame()
        line.setFrameShape(QFrame.Shape.HLine)
        line.setFrameShadow(QFrame.Shadow.Sunken)
        container_layout.addWidget(line)

        grid_layout = QGridLayout()
        grid_layout.setContentsMargins(10, 5, 10, 5)
        grid_layout.setColumnStretch(1, 1)
        container_layout.addLayout(grid_layout)

        container.setSizePolicy(QSizePolicy.Policy.Preferred, QSizePolicy.Policy.Maximum)

        self._layout.addWidget(container)
        return container, grid_layout

    def _build_attribute_header(self, summary: AttributeSummary):
        _, grid = self._create_section_widget("Attribute Header Information")

        grid.addWidget(QLabel("Type Code:"), 0, 0)
        grid.addWidget(QLabel(f"0x{summary.type_code:02X} ({summary.type_name})"), 0, 1)

        grid.addWidget(QLabel("Resident:"), 0, 2)
        grid.addWidget(QLabel("Yes" if not summary.is_non_resident else "No"), 0, 3)

        grid.addWidget(QLabel("Length:"), 1, 0)
        grid.addWidget(QLabel(f"{summary.length} bytes"), 1, 1)

        grid.addWidget(QLabel("Name Length:"), 1, 2)
        grid.addWidget(QLabel(f"{summary.name_length} bytes"), 1, 3)

        grid.addWidget(QLabel("Flags:"), 2, 0)
        grid.addWidget(QLabel(f"0x{summary.flags:02X}"), 2, 1)

        grid.setColumnStretch(1, 1)
        grid.setColumnStretch(3, 1)

    def _render_filename(self, data: FileNameAttr):
        _, grid = self._create_section_widget("Attribute Content")

        field_header = QLabel("Field")
        field_header.setObjectName("gridHeader")
        value_header = QLabel("Value")
        value_header.setObjectName("gridHeader")
        desc_header = QLabel("Description")
        desc_header.setObjectName("gridHeader")

        grid.addWidget(field_header, 0, 0)
        grid.addWidget(value_header, 0, 1)
        grid.addWidget(desc_header, 0, 2)

        rows = [
            ("Creation Time", data.creation_time, "File creation timestamp"),
            ("Modified Time", data.modified_time, "Last write timestamp"),
            ("MFT Modified Time", data.mft_modified_time, "MFT entry update timestamp"),
            ("Access Time", data.accessed_time, "Last access timestamp"),
            ("Attributes Flags", f"0x{data.flags:02X} (ARCHIVE)", "File system flags"),
            ("Allocated Size", f"{data.alloc_size} bytes", "Size allocated on disk"),
            ("Real Size", f"{data.real_size} bytes", "Actual file size")
        ]

        for i, (field, value, desc) in enumerate(rows, start=1):
            grid.addWidget(QLabel(field), i, 0)
            grid.addWidget(QLabel(str(value)), i, 1)
            grid.addWidget(QLabel(f"{desc} placeholder"), i, 2)

        grid.setColumnStretch(2, 1)

    def _render_standard_information(self, data: StandardInfoAttr):
        _, grid = self._create_section_widget("Attribute Content ($STANDARD_INFORMATION)")
        grid.addWidget(QLabel("Not implemented in this example."), 0, 0)


class AttributeView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._attribute_raw_data = None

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
        parsed_content = attribute_data['content']
        raw_data = attribute_data['raw_data']

        has_structured_view = self.structured_view.update_view(parsed_content, entry_data)
        self.hex_view.set_data(raw_data, {})

        if has_structured_view:
            self.view_stack.setCurrentIndex(0)
            self.toggle_view_button.setChecked(False)
            self.toggle_view_button.setText("View Raw")
            self.toggle_view_button.setEnabled(True)
        else:
            self.view_stack.setCurrentIndex(1)
            self.toggle_view_button.setChecked(True)
            self.toggle_view_button.setText("View Raw")
            self.toggle_view_button.setEnabled(False)

    def toggle_view(self):
        if self.toggle_view_button.isChecked():
            self.view_stack.setCurrentIndex(1)
            self.toggle_view_button.setText("View Structured")
        else:
            self.view_stack.setCurrentIndex(0)
            self.toggle_view_button.setText("View Raw")

    def clear_views(self):
        self.structured_view.update_view(None, None)
        self.hex_view.set_data(b'', {})
        self.toggle_view_button.setEnabled(False)
