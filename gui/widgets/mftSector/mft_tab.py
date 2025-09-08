from PyQt6.QtWidgets import (QWidget, QHBoxLayout, QVBoxLayout, QTableWidget,
                             QTableWidgetItem, QAbstractItemView, QHeaderView,
                             QSplitter, QFrame, QLabel, QPushButton, QStyle,
                             QLineEdit)
from PyQt6.QtGui import QIcon, QColor, QPainter
from PyQt6.QtCore import Qt, QSize
from gui.widgets.common.flag_color_delegate import MultiColorFlagsDelegate
import math

class MFTTab(QWidget):
    ENTRIES_PER_PAGE = 50
    ENTRY_TYPE_COLORS = {
        "SYSTEM": QColor("#569cd6"),        # Azul para archivos de sistema
        "ARCHIVE": QColor("#ce9178"),       # Naranja para archivos
        "READ_ONLY": QColor("#808080"),     # Gris para solo lectura
        "HIDDEN": QColor("#65cf63"),        # Verde para ocultos
        "NORMAL": QColor("#9cdcfe"),        # Azul claro para archivos normales
        "DEFAULT": QColor("#d4d4d4")        # Color por defecto
    }

    def __init__(self, logic_handler):
        super().__init__()
        self.logic = logic_handler
        self.current_mft_data = []
        self.total_entries = 0
        self.total_pages = 0
        self.current_page = 0
        self.icons = {}
        self.setupUi()

    @staticmethod
    def recolor_icon(icon: QIcon, color: QColor) -> QIcon:
        pixmap = icon.pixmap(QSize(24, 24))
        painter = QPainter(pixmap)
        painter.setCompositionMode(QPainter.CompositionMode.CompositionMode_SourceIn)
        painter.fillRect(pixmap.rect(), color)
        painter.end()
        return QIcon(pixmap)

    def setupUi(self):
        main_layout = QHBoxLayout(self)
        splitter = QSplitter(Qt.Orientation.Horizontal)
        main_layout.addWidget(splitter)

        left_panel = QFrame()
        left_layout = QVBoxLayout(left_panel)
        left_layout.setContentsMargins(0,0,0,0)
        left_layout.setSpacing(10)

        header_label = QLabel("MFT ENTRIES")
        header_label.setObjectName("panelHeader")
        left_layout.addWidget(header_label)

        pagination_controls = self._create_pagination_controls()
        left_layout.addWidget(pagination_controls)

        self.mft_table = self._create_mft_table()
        left_layout.addWidget(self.mft_table)

        right_panel = QFrame()
        right_panel.setObjectName("detailsPanel")
        right_layout = QVBoxLayout(right_panel)
        right_layout.setContentsMargins(15, 15, 15, 15)
        right_layout.setSpacing(10)

        attributes_header = QLabel("ATTRIBUTES")
        attributes_header.setObjectName("panelHeader")
        right_layout.addWidget(attributes_header)

        self.details_title = QLabel("Select an entry from the left")
        self.details_title.setObjectName("detailsTitle")
        right_layout.addWidget(self.details_title)
        self.attributes_frame = QFrame()
        self.attributes_layout = QVBoxLayout(self.attributes_frame)
        self.attributes_layout.setContentsMargins(0,0,0,0)
        self.attributes_layout.setSpacing(8)
        right_layout.addWidget(self.attributes_frame)
        right_layout.addStretch()
        self.view_entry_btn = QPushButton("View Entry Structure →")
        self.view_entry_btn.setObjectName("actionButton")
        self.view_entry_btn.hide()
        self.view_entry_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        right_layout.addWidget(self.view_entry_btn)
        self.view_index_btn = QPushButton("View Index Tree Structure →")
        self.view_index_btn.setObjectName("actionButton")
        self.view_index_btn.hide()
        self.view_index_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        right_layout.addWidget(self.view_index_btn)

        splitter.addWidget(left_panel)
        splitter.addWidget(right_panel)
        splitter.setSizes([600, 400])

    def _create_pagination_controls(self) -> QWidget:
        container = QFrame()
        container.setObjectName("paginationControls")
        layout = QHBoxLayout(container)
        layout.setContentsMargins(5, 5, 5, 5)

        style = self.style()
        icon_color_active = QColor("#d4d4d4")
        icon_color_disabled = QColor("#6a6a6a")

        assert style is not None

        icon_first = style.standardIcon(QStyle.StandardPixmap.SP_MediaSkipBackward)
        self.icons['first_active'] = self.recolor_icon(icon_first, icon_color_active)
        self.icons['first_disabled'] = self.recolor_icon(icon_first, icon_color_disabled)
        self.first_page_btn = QPushButton()

        icon_prev = style.standardIcon(QStyle.StandardPixmap.SP_MediaSeekBackward)
        self.icons['prev_active'] = self.recolor_icon(icon_prev, icon_color_active)
        self.icons['prev_disabled'] = self.recolor_icon(icon_prev, icon_color_disabled)
        self.prev_page_btn = QPushButton()

        self.page_input = QLineEdit("1")
        self.page_input.setFixedWidth(70)
        self.page_label = QLabel("/ 1")

        icon_next = style.standardIcon(QStyle.StandardPixmap.SP_MediaSeekForward)
        self.icons['next_active'] = self.recolor_icon(icon_next, icon_color_active)
        self.icons['next_disabled'] = self.recolor_icon(icon_next, icon_color_disabled)
        self.next_page_btn = QPushButton()

        icon_last = style.standardIcon(QStyle.StandardPixmap.SP_MediaSkipForward)
        self.icons['last_active'] = self.recolor_icon(icon_last, icon_color_active)
        self.icons['last_disabled'] = self.recolor_icon(icon_last, icon_color_disabled)
        self.last_page_btn = QPushButton()

        self.first_page_btn.clicked.connect(lambda: self.go_to_page(0))
        self.prev_page_btn.clicked.connect(lambda: self.go_to_page(self.current_page - 1))
        self.next_page_btn.clicked.connect(lambda: self.go_to_page(self.current_page + 1))
        self.last_page_btn.clicked.connect(lambda: self.go_to_page(self.total_pages - 1))
        self.page_input.returnPressed.connect(self._go_to_page_from_input)

        self.page_label.hide()
        self.last_page_btn.hide()

        layout.addWidget(self.first_page_btn)
        layout.addWidget(self.prev_page_btn)
        layout.addWidget(self.page_input)
        layout.addWidget(self.page_label)
        layout.addWidget(self.next_page_btn)
        layout.addWidget(self.last_page_btn)
        layout.addStretch()
        return container

    def _create_mft_table(self):
        table = QTableWidget()
        table.setColumnCount(3)
        table.setHorizontalHeaderLabels(["Entry", "Name", "Type"])
        table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        table.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)
        table.verticalHeader().setVisible(False)
        header = table.horizontalHeader()
        header.setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
        header.setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)
        header.setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)
        table.itemSelectionChanged.connect(self._on_entry_selected)
        flags_delegate = MultiColorFlagsDelegate(self.ENTRY_TYPE_COLORS, self)
        table.setItemDelegateForColumn(2, flags_delegate)
        return table

    def load_initial_data(self):
        """Carga la información inicial para la paginación."""
        try:
            self.total_entries = self.logic.get_mft_total_entries()
        except Exception as e:
            print(f"Error getting total MFT entries: {e}")
            self.total_entries = 0

        if self.total_entries > 0:
            self.total_pages = math.ceil(self.total_entries / self.ENTRIES_PER_PAGE)
        else:
            self.total_pages = 1

        self.page_label.setText(f"/ {self.total_pages:,}")
        self.go_to_page(0)

    def go_to_page(self, page_num):
        if page_num < 0:
            return

        start_entry = page_num * self.ENTRIES_PER_PAGE

        page_data = self.logic.get_mft_entry_details(start_entry, self.ENTRIES_PER_PAGE)
        new_entries = page_data.get('entries', [])
        slots_checked = page_data.get('slots_checked', 0)

        if not new_entries and page_num > 0:
            self.page_input.setText(str(self.current_page + 1))
            return

        self.current_page = page_num
        self.current_mft_data = new_entries
        self._update_mft_table()
        self.page_input.setText(str(self.current_page + 1))

        is_not_first = self.current_page > 0
        self.first_page_btn.setEnabled(is_not_first)
        self.first_page_btn.setIcon(self.icons['first_active'] if is_not_first else self.icons['first_disabled'])
        self.prev_page_btn.setEnabled(is_not_first)
        self.prev_page_btn.setIcon(self.icons['prev_active'] if is_not_first else self.icons['prev_disabled'])

        has_next_page = slots_checked == self.ENTRIES_PER_PAGE
        self.next_page_btn.setEnabled(has_next_page)
        self.next_page_btn.setIcon(self.icons['next_active'] if has_next_page else self.icons['next_disabled'])
        self.last_page_btn.setEnabled(has_next_page)
        self.last_page_btn.setIcon(self.icons['last_active'] if has_next_page else self.icons['last_disabled'])

    def _go_to_page_from_input(self):
        try:
            page_num = int(self.page_input.text()) - 1
            self.go_to_page(page_num)
        except ValueError:
            self.page_input.setText(str(self.current_page + 1))

    def _update_mft_table(self):
        self.mft_table.clearSelection()
        self.mft_table.setRowCount(len(self.current_mft_data))

        for row, entry_data in enumerate(self.current_mft_data):
            self.mft_table.setItem(row, 0, QTableWidgetItem(str(entry_data['entry_number'])))
            self.mft_table.setItem(row, 1, QTableWidgetItem(entry_data['file_name']))

            flags_str = entry_data.get('flags_string', 'N/A')
            type_item = QTableWidgetItem(flags_str)

            upper_flags = flags_str.upper()
            color = self.ENTRY_TYPE_COLORS["DEFAULT"]

            if "SYSTEM" in upper_flags:
                color = self.ENTRY_TYPE_COLORS["SYSTEM"]
            elif "ARCHIVE" in upper_flags:
                color = self.ENTRY_TYPE_COLORS["ARCHIVE"]
            elif "READ_ONLY" in upper_flags:
                color = self.ENTRY_TYPE_COLORS["READ_ONLY"]
            elif "HIDDEN" in upper_flags:
                color = self.ENTRY_TYPE_COLORS["HIDDEN"]
            elif "NORMAL" in upper_flags:
                color = self.ENTRY_TYPE_COLORS["NORMAL"]

            type_item.setForeground(color)
            self.mft_table.setItem(row, 2, type_item)

    def _on_entry_selected(self):
        selected_rows = self.mft_table.selectionModel().selectedRows()
        if not selected_rows:
            self.details_title.setText("Select an entry from the left")
            self.view_entry_btn.hide()
            self.view_index_btn.hide()
            while self.attributes_layout.count():
                child = self.attributes_layout.takeAt(0)
                if child.widget():
                    child.widget().deleteLater()
            return

        selected_row_index = selected_rows[0].row()
        selected_entry = self.current_mft_data[selected_row_index]
        self.details_title.setText(f"Attributes for Entry {selected_entry['entry_number']}: {selected_entry['file_name']}")

        while self.attributes_layout.count():
            child = self.attributes_layout.takeAt(0)
            assert child is not None
            if child.widget():
                child.widget().deleteLater()

        has_index_attribute = False
        for attr in selected_entry['attributes']:
            attr_text = f"{attr['type_name']}"
            if attr['is_non_resident']:
                attr_text += " (Non-resident)"
            attr_button = QPushButton(f"{attr_text} →")
            attr_button.setObjectName("attributeButton")
            attr_button.setCursor(Qt.CursorShape.PointingHandCursor)
            attr_button.setLayoutDirection(Qt.LayoutDirection.RightToLeft)
            self.attributes_layout.addWidget(attr_button)
            if "INDEX" in attr['type_name'].upper():
                has_index_attribute = True

        self.view_entry_btn.show()
        self.view_index_btn.setVisible(has_index_attribute)
