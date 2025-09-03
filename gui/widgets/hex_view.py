from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QPushButton,
                             QLineEdit, QTableWidget, QTableWidgetItem, QHeaderView,
                             QAbstractItemView, QApplication, QMessageBox)
from PyQt6.QtGui import QFont, QColor
from PyQt6.QtCore import Qt

class HexView(QWidget):
    # Provisional
    COLOR_PALETTE = {
        "default": QColor("#d4d4d4"),
        "metadata": QColor("#87ceeb"),
        "boot_sector": QColor("#90ee90"),
        "mft_record": QColor("#ffa07a"),
        "data": QColor("#ffd700"),
    }

    def __init__(self, parent=None):
        super().__init__(parent)
        self.font = QFont("Fira Code", 11)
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
        self.hex_table.setFont(self.font)
        self.hex_table.setColumnCount(18)
        self.hex_table.verticalHeader().setVisible(False)
        self.hex_table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.hex_table.setSelectionMode(QAbstractItemView.SelectionMode.ExtendedSelection)

        headers = ["Offset"] + [f"{i:02X}" for i in range(16)] + ["ASCII"]
        self.hex_table.setHorizontalHeaderLabels(headers)
        self.hex_table.horizontalHeader().setFont(self.font)

        self.hex_table.horizontalHeader().setSectionResizeMode(0, QHeaderView.ResizeMode.ResizeToContents)
        for i in range(1, 17):
            self.hex_table.horizontalHeader().setSectionResizeMode(i, QHeaderView.ResizeMode.ResizeToContents)
        self.hex_table.horizontalHeader().setSectionResizeMode(17, QHeaderView.ResizeMode.Stretch)

        main_layout.addWidget(self.hex_table)

        self.copy_hex_button.clicked.connect(self.copy_hex)
        self.copy_ascii_button.clicked.connect(self.copy_ascii)
        self.goto_offset_button.clicked.connect(self.goto_offset)

    def set_data(self, byte_data: bytes, color_map: dict = None):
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
            offset_item.setFont(self.font)
            self.hex_table.setItem(row, 0, offset_item)

            chunk = self.byte_data[offset:offset + 16]
            ascii_repr = ""

            for i in range(16):
                byte_offset = offset + i
                if i < len(chunk):
                    byte_value = chunk[i]
                    hex_item = QTableWidgetItem(f"{byte_value:02X}")
                    hex_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)

                    color_key = self.color_map.get(byte_offset, "default")
                    color = self.COLOR_PALETTE.get(color_key, self.COLOR_PALETTE["default"])
                    hex_item.setForeground(color)

                    self.hex_table.setItem(row, i + 1, hex_item)

                    char = chr(byte_value) if 32 <= byte_value <= 126 else '.'
                    ascii_repr += char
                else:
                    self.hex_table.setItem(row, i + 1, QTableWidgetItem(""))

            ascii_item = QTableWidgetItem(ascii_repr)
            self.hex_table.setItem(row, 17, ascii_item)

    def get_selected_bytes(self):
        selected_bytes = bytearray()
        selected_ranges = self.hex_table.selectedRanges()
        if not selected_ranges:
            return None, None

        min_row, max_row = float('inf'), float('-inf')
        for s_range in selected_ranges:
            min_row = min(min_row, s_range.topRow())
            max_row = max(max_row, s_range.bottomRow())

        start_offset = min_row * 16
        end_offset = (max_row + 1) * 16
        return self.byte_data[start_offset:end_offset]

    def copy_hex(self):
        selected_data = self.get_selected_bytes()
        if selected_data:
            hex_string = ' '.join(f'{b:02x}' for b in selected_data)
            QApplication.clipboard().setText(hex_string)

    def copy_ascii(self):
        selected_data = self.get_selected_bytes()
        if selected_data:
            ascii_string = ''.join(chr(b) if 32 <= b <= 126 else '.' for b in selected_data)
            QApplication.clipboard().setText(ascii_string)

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
