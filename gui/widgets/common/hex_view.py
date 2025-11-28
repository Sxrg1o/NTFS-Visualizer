from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QPushButton,
                             QLineEdit, QTableWidget, QTableWidgetItem, QHeaderView,
                             QAbstractItemView, QApplication, QMessageBox, QLabel,
                             QTableWidgetSelectionRange)
from PyQt6.QtGui import QFont, QColor, QFontMetrics
from PyQt6.QtCore import Qt
from gui.widgets.common.ascii_color_delegate import AsciiColorDelegate
from typing import Optional

class HexView(QWidget):
    COLOR_PALETTE = {
        "default": QColor("#cccccc"),
        "color_0": QColor("#4FC1FF"),
        "color_1": QColor("#A2E691"),
        "color_2": QColor("#FFD166"),
        "color_3": QColor("#E88388"),
        "color_4": QColor("#D4A4FF"),
        "color_5": QColor("#4FD6BE"),
        "highlight": QColor("#FFF59D"),
    }

    PAGE_SIZE = 512

    def __init__(self, parent=None):
        super().__init__(parent)
        self.hex_font = QFont("Courier", 11)
        self.byte_data = b''
        self.color_map = {}
        self.data_fetcher = None
        self.total_size = 0
        self.current_offset = 0

        self.setupUi()

    def setupUi(self):
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.setSpacing(5)

        toolbar_layout = QHBoxLayout()
        self.copy_hex_button = QPushButton("Copy Hex")
        self.copy_ascii_button = QPushButton("Copy ASCII")

        self.prev_btn = QPushButton("◄")
        self.prev_btn.setFixedWidth(30)
        self.prev_btn.setStyleSheet("padding: 2px; font-weight: bold;")
        self.prev_btn.clicked.connect(self.prev_page)

        self.offset_label = QLabel("0 / 0 bytes")
        self.offset_label.setStyleSheet("color: #a0a0a0; font-family: monospace;")
        self.offset_label.setAlignment(Qt.AlignmentFlag.AlignCenter)

        self.next_btn = QPushButton("►")
        self.next_btn.setFixedWidth(30)
        self.next_btn.setStyleSheet("padding: 2px; font-weight: bold;")
        self.next_btn.clicked.connect(self.next_page)

        self.goto_offset_input = QLineEdit()
        self.goto_offset_input.setPlaceholderText("Go to offset (hex)...")
        self.goto_offset_input.setFixedWidth(150)
        self.goto_offset_button = QPushButton("Go")
        self.goto_offset_button.clicked.connect(self.goto_offset)

        toolbar_layout.addWidget(self.copy_hex_button)
        toolbar_layout.addWidget(self.copy_ascii_button)
        toolbar_layout.addStretch()
        toolbar_layout.addWidget(self.prev_btn)
        toolbar_layout.addWidget(self.offset_label)
        toolbar_layout.addWidget(self.next_btn)
        toolbar_layout.addSpacing(10)
        toolbar_layout.addWidget(self.goto_offset_input)
        toolbar_layout.addWidget(self.goto_offset_button)

        main_layout.addLayout(toolbar_layout)

        self.hex_table = QTableWidget()
        self.hex_table.setObjectName("hexTableView")
        self.hex_table.setFont(self.hex_font)
        self.hex_table.setColumnCount(18)

        verticalHeader = self.hex_table.verticalHeader()
        if verticalHeader: verticalHeader.setVisible(False)

        self.hex_table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.hex_table.setSelectionMode(QAbstractItemView.SelectionMode.ExtendedSelection)
        self.hex_table.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)

        headers = ["Offset"] + [f"{i:02X}" for i in range(16)] + ["ASCII"]
        self.hex_table.setHorizontalHeaderLabels(headers)

        horizontalHeader = self.hex_table.horizontalHeader()
        if horizontalHeader:
            font_metrics = QFontMetrics(self.hex_font)
            byte_col_width = font_metrics.horizontalAdvance("FF") + 12
            horizontalHeader.setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
            for i in range(1, 17):
                self.hex_table.setColumnWidth(i, byte_col_width)
            self.hex_table.setColumnWidth(17, (font_metrics.horizontalAdvance("W") + 8) * 16)
            horizontalHeader.setSectionResizeMode(17, QHeaderView.ResizeMode.Stretch)

        self.ascii_delegate = AsciiColorDelegate(self.hex_font, self.COLOR_PALETTE, self)
        self.hex_table.setItemDelegateForColumn(17, self.ascii_delegate)

        main_layout.addWidget(self.hex_table)

        self.copy_hex_button.clicked.connect(self.copy_hex)
        self.copy_ascii_button.clicked.connect(self.copy_ascii)

    def set_data(self, byte_data: bytes, color_map: dict):
        self.load_data_paginated(
            fetcher=lambda offset, size: byte_data[offset : offset + size],
            total_size=len(byte_data),
            color_map=color_map
        )

    def load_data_paginated(self, fetcher, total_size: int, color_map: Optional[dict] = None):
        self.data_fetcher = fetcher
        self.total_size = total_size
        self.color_map = color_map if color_map is not None else {}
        self.current_offset = 0
        self._refresh_view()

    def _refresh_view(self):
        if not self.data_fetcher:
            return

        self.byte_data = self.data_fetcher(self.current_offset, self.PAGE_SIZE)

        can_prev = self.current_offset > 0
        can_next = (self.current_offset + len(self.byte_data)) < self.total_size

        self.prev_btn.setEnabled(can_prev)
        self.next_btn.setEnabled(can_next)

        end_display = self.current_offset + len(self.byte_data)
        self.offset_label.setText(f"{self.current_offset} - {end_display} / {self.total_size}")

        self.populate_table()

    def prev_page(self):
        if self.current_offset > 0:
            self.current_offset = max(0, self.current_offset - self.PAGE_SIZE)
            self._refresh_view()

    def next_page(self):
        if (self.current_offset + self.PAGE_SIZE) < self.total_size:
            self.current_offset += self.PAGE_SIZE
            self._refresh_view()

    def populate_table(self):
        self.hex_table.clearContents()
        num_rows = (len(self.byte_data) + 15) // 16
        self.hex_table.setRowCount(num_rows)

        for row in range(num_rows):
            global_offset = self.current_offset + (row * 16)

            offset_item = QTableWidgetItem(f"{global_offset:08X}")
            offset_item.setFont(self.hex_font)
            self.hex_table.setItem(row, 0, offset_item)

            chunk_start = row * 16
            chunk_end = min(chunk_start + 16, len(self.byte_data))
            chunk = self.byte_data[chunk_start:chunk_end]

            row_color_map = {k: v for k, v in self.color_map.items()
                             if global_offset <= k < global_offset + 16}

            ascii_item = QTableWidgetItem()
            ascii_item.setData(Qt.ItemDataRole.DisplayRole, (chunk, row_color_map, global_offset))
            ascii_item.setFont(self.hex_font)
            self.hex_table.setItem(row, 17, ascii_item)

            for i in range(16):
                byte_global_pos = global_offset + i
                if i < len(chunk):
                    byte_value = chunk[i]
                    color_key = self.color_map.get(byte_global_pos, "default")
                    color = self.COLOR_PALETTE.get(color_key, self.COLOR_PALETTE["default"])

                    hex_item = QTableWidgetItem(f"{byte_value:02X}")
                    hex_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)
                    hex_item.setForeground(color)
                    self.hex_table.setItem(row, i + 1, hex_item)
                else:
                    self.hex_table.setItem(row, i + 1, QTableWidgetItem(""))

    def highlight_range(self, start_offset: int, size: int):
        if start_offset < self.current_offset or start_offset >= (self.current_offset + self.PAGE_SIZE):
            new_page_offset = (start_offset // self.PAGE_SIZE) * self.PAGE_SIZE
            self.current_offset = new_page_offset
            self._refresh_view()

        if not self.byte_data: return

        rel_start = max(0, start_offset - self.current_offset)
        rel_end = min(len(self.byte_data) - 1, (start_offset + size - 1) - self.current_offset)

        if rel_start > rel_end: return

        start_row = rel_start // 16
        start_col = (rel_start % 16) + 1
        end_row = rel_end // 16
        end_col = (rel_end % 16) + 1

        self.hex_table.clearSelection()

        self.hex_table.setRangeSelected(
            QTableWidgetSelectionRange(start_row, start_col, end_row, end_col), True
        )

        for r in range(start_row, end_row + 1):
             self.hex_table.setRangeSelected(
                QTableWidgetSelectionRange(r, 17, r, 17), True
            )

        self.hex_table.scrollToItem(self.hex_table.item(start_row, 0), QAbstractItemView.ScrollHint.PositionAtTop)

    def get_selected_bytes(self):
        if not self.byte_data: return None
        selected_bytes = bytearray()
        selected_indexes = []
        for index in self.hex_table.selectedIndexes():
            if 1 <= index.column() <= 16:
                byte_idx = index.row() * 16 + (index.column() - 1)
                if byte_idx < len(self.byte_data):
                    selected_indexes.append(byte_idx)

        for idx in sorted(list(set(selected_indexes))):
            selected_bytes.append(self.byte_data[idx])
        return selected_bytes

    def copy_hex(self):
        data = self.get_selected_bytes()
        if data:
            clipboard = QApplication.clipboard()
            assert clipboard is not None
            clipboard.setText(' '.join(f'{b:02x}' for b in data))

    def copy_ascii(self):
        data = self.get_selected_bytes()
        if data:
            clipboard = QApplication.clipboard()
            assert clipboard is not None
            clipboard.setText(''.join(chr(b) if 32 <= b <= 126 else '.' for b in data))

    def goto_offset(self):
        try:
            offset = int(self.goto_offset_input.text(), 16)
            if 0 <= offset < self.total_size:
                new_page = (offset // self.PAGE_SIZE) * self.PAGE_SIZE
                self.current_offset = new_page
                self._refresh_view()
                self.highlight_range(offset, 1)
            else:
                QMessageBox.warning(self, "Error", "Offset fuera de rango.")
        except ValueError:
            QMessageBox.warning(self, "Error", "Offset inválido.")
