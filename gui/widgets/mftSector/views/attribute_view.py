from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QLabel, QStackedWidget,
                               QPushButton, QHBoxLayout, QSpacerItem, QSizePolicy, QFormLayout)
from PyQt6.QtCore import Qt

from gui.utils.signals import app_signals

from logic.ntfs.models import FileNameAttr, MFTEntry, StandardInfoAttr, DataDetail
from gui.widgets.common.hex_view import HexView

class StructuredAttributeView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._layout = QVBoxLayout(self)
        self._layout.setAlignment(Qt.AlignmentFlag.AlignTop)
        self.setLayout(self._layout)
        self.entry_data: MFTEntry | None = None

    def update_view(self, content, entry_data: MFTEntry | None):
        while self._layout.count():
            child = self._layout.takeAt(0)
            assert child is not None
            widget = child.widget()
            if widget:
                widget.deleteLater()

        renderers = {
            StandardInfoAttr: self._render_standard_information,
            FileNameAttr: self._render_filename,
            DataDetail: self._render_data_detail,
        }

        content_type = type(content)
        renderer = renderers.get(content_type)

        if renderer:
            renderer(content)
        elif isinstance(content, bytes):
            self._layout.addWidget(QLabel("Check Raw Attribute"))
        else:
            self._layout.addWidget(QLabel(f"Not implemented view: {content_type.__name__}"))

    def _render_standard_information(self, data: StandardInfoAttr):
        form_layout = QFormLayout()
        form_layout.addRow("Creation Time:", QLabel(str(data.creation_time)))
        form_layout.addRow("Modification Time:", QLabel(str(data.modified_time)))
        form_layout.addRow("MFT Modification Time:", QLabel(str(data.mft_modified_time)))
        form_layout.addRow("Access Time:", QLabel(str(data.accessed_time)))
        container = QWidget()
        container.setLayout(form_layout)
        self._layout.addWidget(container)

    def _render_filename(self, data: FileNameAttr):
        form_layout = QFormLayout()
        form_layout.addRow("Parent Directory Reference:", QLabel(str(data.parent_reference)))
        form_layout.addRow("Allocated size:", QLabel(str(data.alloc_size)))
        form_layout.addRow("Flags:", QLabel(str(data.flags)))
        container = QWidget()
        container.setLayout(form_layout)
        self._layout.addWidget(container)

    def _render_data_detail(self, data: DataDetail):
        pass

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

        self.structured_view.update_view(parsed_content, entry_data)
        self.hex_view.set_data(raw_data, {})

        has_structured_view = not isinstance(parsed_content, (bytes, DataDetail))

        if has_structured_view:
            self.view_stack.setCurrentIndex(0)
            self.toggle_view_button.setChecked(False)
            self.toggle_view_button.setText("View Raw")
            self.toggle_view_button.setEnabled(True)
        else:
            self.view_stack.setCurrentIndex(1)
            self.toggle_view_button.setChecked(True)
            self.toggle_view_button.setText("View Structured")
            self.toggle_view_button.setEnabled(True)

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
