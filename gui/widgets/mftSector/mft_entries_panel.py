import math
from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QLabel, QFrame,
                             QTableWidget, QTableWidgetItem, QHeaderView, QPushButton,
                             QLineEdit, QStyle, QAbstractItemView)
from PyQt6.QtCore import pyqtSignal, QSize
from PyQt6.QtGui import QIcon, QColor, QPainter
from gui.widgets.common.flag_color_delegate import MultiColorFlagsDelegate

class MFTEntriesPanel(QWidget):
    ENTRIES_PER_PAGE = 50

    @staticmethod
    def recolor_icon(icon: QIcon, color: QColor) -> QIcon:
        pixmap = icon.pixmap(QSize(24, 24))
        painter = QPainter(pixmap)
        painter.setCompositionMode(QPainter.CompositionMode.CompositionMode_SourceIn)
        painter.fillRect(pixmap.rect(), color)
        painter.end()
        return QIcon(pixmap)

    entry_selected = pyqtSignal(dict)
    selection_cleared = pyqtSignal()

    def __init__(self, logic_handler, parent=None):
        super().__init__(parent)
        self.logic = logic_handler
        self.current_mft_data = []
        self.current_page = 0
        self.total_pages = 1
        self.total_entries = 0
        self.icons = {}

        self.setupUi()

    def setupUi(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(10)

        header_label = QLabel("MFT ENTRIES")
        header_label.setObjectName("panelHeader")

        pagination_widget = self._create_pagination_controls()

        self.mft_table = self._create_mft_table()
        self.mft_table.itemSelectionChanged.connect(self._on_entry_selected)

        layout.addWidget(header_label)
        layout.addWidget(pagination_widget)
        layout.addWidget(self.mft_table)

    def load_initial_data(self):
        try:
            self.total_entries = self.logic.get_mft_total_entries()
        except Exception as e:
            self.total_entries = 0

        if self.total_entries > 0:
            self.total_pages = math.ceil(self.total_entries / self.ENTRIES_PER_PAGE)
            self.page_label.show()
            self.last_page_btn.show()
        else:
            self.total_pages = 1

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

        self.first_page_btn.setIcon(self.icons['first_disabled'])
        self.prev_page_btn.setIcon(self.icons['prev_disabled'])
        self.next_page_btn.setIcon(self.icons['next_disabled'])
        self.last_page_btn.setIcon(self.icons['last_disabled'])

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

    def _update_pagination_state(self, slots_checked):
        self.page_input.setText(str(self.current_page + 1))
        self.page_label.setText(f"/ {self.total_pages:,}")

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

    def _create_mft_table(self):
        table = QTableWidget()

        table.setColumnCount(3)
        table.setHorizontalHeaderLabels(["Entry", "Name", "Type"])
        table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        table.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)

        verticalHeader = table.verticalHeader()
        assert verticalHeader is not None
        verticalHeader.setVisible(False)

        header = table.horizontalHeader()
        assert header is not None
        header.setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
        header.setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)
        header.setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)

        table.itemSelectionChanged.connect(self._on_entry_selected)

        flags_delegate = MultiColorFlagsDelegate(self)
        table.setItemDelegateForColumn(2, flags_delegate)

        return table

    def _update_mft_table(self):
        self.mft_table.clearSelection()
        self.mft_table.setRowCount(len(self.current_mft_data))

        for row, entry_data in enumerate(self.current_mft_data):
            self.mft_table.setItem(row, 0, QTableWidgetItem(str(entry_data['entry_number'])))
            self.mft_table.setItem(row, 1, QTableWidgetItem(entry_data['file_name']))

            flags_str = entry_data.get('flags_string', 'N/A')
            type_item = QTableWidgetItem(flags_str)
            self.mft_table.setItem(row, 2, type_item)

    def _on_entry_selected(self):
        selection_model = self.mft_table.selectionModel()
        if selection_model and selection_model.selectedRows():
            selected_row_index = selection_model.selectedRows()[0].row()
            if selected_row_index < len(self.current_mft_data):
                self.entry_selected.emit(self.current_mft_data[selected_row_index])
        else:
            self.selection_cleared.emit()
