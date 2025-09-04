from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QPushButton,
                             QLineEdit, QTableWidget, QTableWidgetItem, QHeaderView,
                             QAbstractItemView, QApplication, QMessageBox, QTableWidgetSelectionRange)
from PyQt6.QtGui import QFont, QColor, QFontMetrics
from PyQt6.QtCore import Qt
from gui.widgets.common.ascii_color_delegate import AsciiColorDelegate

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

    def __init__(self, parent=None):
        super().__init__(parent)
        self.hex_font = QFont("Courier", 11)
        self.byte_data = b''
        self.color_map = {}
        self.setupUi()

    def setupUi(self):
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.setSpacing(10)

        toolbar_layout = QHBoxLayout()
        self.copy_hex_button = QPushButton("Copy Hex")
        self.copy_ascii_button = QPushButton("Copy ASCII")
        self.goto_offset_input = QLineEdit()
        self.goto_offset_input.setPlaceholderText("Go to offset (hex)...")
        self.goto_offset_button = QPushButton("Go")

        toolbar_layout.addWidget(self.copy_hex_button)
        toolbar_layout.addWidget(self.copy_ascii_button)
        toolbar_layout.addStretch()
        toolbar_layout.addWidget(self.goto_offset_input)
        toolbar_layout.addWidget(self.goto_offset_button)

        main_layout.addLayout(toolbar_layout)

        self.hex_table = QTableWidget()
        self.hex_table.setObjectName("hexTableView")
        self.hex_table.setFont(self.hex_font)
        self.hex_table.setColumnCount(18)
        verticalHeader = self.hex_table.verticalHeader()
        if verticalHeader:
            verticalHeader.setVisible(False)
        self.hex_table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.hex_table.setSelectionMode(QAbstractItemView.SelectionMode.ExtendedSelection)
        self.hex_table.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)

        headers = ["Offset"] + [f"{i:02X}" for i in range(16)] + ["ASCII"]
        self.hex_table.setHorizontalHeaderLabels(headers)
        horizontalHeader = self.hex_table.horizontalHeader()
        if horizontalHeader:
            horizontalHeader.setFont(self.hex_font)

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
        self.goto_offset_button.clicked.connect(self.goto_offset)

    def set_data(self, byte_data: bytes, color_map: dict):
        self.byte_data = byte_data
        self.color_map = color_map if color_map else {}
        self.populate_table()

    def populate_table(self):
        self.hex_table.clearContents()
        num_rows = (len(self.byte_data) + 15) // 16
        self.hex_table.setRowCount(num_rows)

        for row in range(num_rows):
            offset = row * 16

            offset_item = QTableWidgetItem(f"{offset:08X}")
            offset_item.setFont(self.hex_font)
            self.hex_table.setItem(row, 0, offset_item)

            chunk = self.byte_data[offset:offset + 16]

            row_color_map = {k: v for k, v in self.color_map.items()
                                if offset <= k < offset + 16}

            ascii_item = QTableWidgetItem()
            ascii_item.setData(Qt.ItemDataRole.DisplayRole, (chunk, row_color_map, offset))
            ascii_item.setFont(self.hex_font)
            self.hex_table.setItem(row, 17, ascii_item)

            for i in range(16):
                byte_offset = offset + i
                if i < len(chunk):
                    byte_value = chunk[i]

                    color_key = self.color_map.get(byte_offset, "default")
                    color = self.COLOR_PALETTE.get(color_key, self.COLOR_PALETTE["default"])

                    hex_item = QTableWidgetItem(f"{byte_value:02X}")
                    hex_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)
                    hex_item.setForeground(color)
                    self.hex_table.setItem(row, i + 1, hex_item)

                else:
                    self.hex_table.setItem(row, i + 1, QTableWidgetItem(""))

    def highlight_range(self, start_offset: int, size: int):
        if not self.byte_data:
            return

        self.hex_table.clearSelection()

        start_row = start_offset // 16
        start_col_hex = (start_offset % 16) + 1
        start_col_ascii = 17

        end_offset = start_offset + size - 1
        end_row = end_offset // 16
        end_col_hex = (end_offset % 16) + 1
        end_col_ascii = 17

        hex_selection_range = QTableWidgetSelectionRange(start_row, start_col_hex, end_row, end_col_hex)
        self.hex_table.setRangeSelected(hex_selection_range, True)

        for r in range(start_row, end_row + 1):
            ascii_selection_range = QTableWidgetSelectionRange(r, start_col_ascii, r, end_col_ascii)
            self.hex_table.setRangeSelected(ascii_selection_range, True)

        start_item = self.hex_table.item(start_row, 0)
        if start_item:
            self.hex_table.scrollToItem(start_item, QAbstractItemView.ScrollHint.PositionAtTop)

    def get_selected_bytes(self):
        if not self.byte_data: return None

        selected_bytes = bytearray()
        selected_indices = sorted(list(set(index.row() * 16 + (index.column() - 1) for index in self.hex_table.selectedIndexes() if 1 <= index.column() <= 16)))

        if not selected_indices: return None

        for index in selected_indices:
            if index < len(self.byte_data):
                selected_bytes.append(self.byte_data[index])

        return selected_bytes

    def copy_hex(self):
        selected_data = self.get_selected_bytes()
        if selected_data:
            hex_string = ' '.join(f'{b:02x}' for b in selected_data)
            clipboard = QApplication.clipboard()
            if clipboard:
                clipboard.setText(hex_string)

    def copy_ascii(self):
        selected_data = self.get_selected_bytes()
        if selected_data:
            ascii_string = ''.join(chr(b) if 32 <= b <= 126 else '.' for b in selected_data)
            clipboard = QApplication.clipboard()
            if clipboard:
                clipboard.setText(ascii_string)

    def goto_offset(self):
        try:
            offset_str = self.goto_offset_input.text()
            offset = int(offset_str, 16)
            row = offset // 16
            if 0 <= row < self.hex_table.rowCount():
                self.hex_table.scrollToItem(self.hex_table.item(row, 0), QAbstractItemView.ScrollHint.PositionAtTop)
                self.hex_table.selectRow(row)
            else:
                QMessageBox.warning(self, "Offset inválido", f"El offset {offset_str} está fuera del rango.")
        except ValueError:
            QMessageBox.warning(self, "Entrada inválida", "Por favor, introduce un offset hexadecimal válido.")
