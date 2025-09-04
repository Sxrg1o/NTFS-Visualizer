from PyQt6.QtWidgets import (QWidget, QVBoxLayout,
                             QSizePolicy, QFrame, QPushButton, QHBoxLayout,
                             QTableWidget, QTableWidgetItem, QButtonGroup,
                             QStackedWidget, QAbstractItemView, QHeaderView)
from PyQt6.QtGui import QFont, QFontMetrics

from gui.widgets.common.hex_view import HexView

class BootSectorTab(QWidget):
    def __init__(self, logic_handler):
        super().__init__()
        self.logic = logic_handler
        self.structured_data = []
        self.setupUi()
        self.load_initial_data()

    def setupUi(self):
        main_layout = QHBoxLayout(self)
        main_layout.setContentsMargins(20, 20, 20, 20)
        main_layout.setSpacing(20)

        view_panel = QWidget()
        view_layout = QVBoxLayout(view_panel)
        view_layout.setContentsMargins(0, 0, 0, 0)
        view_layout.setSpacing(15)

        self.view_stack = QStackedWidget()
        self.structured_table = self.create_structured_table()
        self.hex_view = HexView()

        self.view_stack.addWidget(self.structured_table)
        self.view_stack.addWidget(self.hex_view)

        view_layout.addWidget(self.view_stack)
        main_layout.addWidget(view_panel, 1)

        control_panel = QWidget()
        control_panel.setFixedWidth(100)
        control_layout = QVBoxLayout(control_panel)
        control_layout.setContentsMargins(0, 0, 0, 0)

        self.view_button_group = QButtonGroup(self)
        self.view_button_group.setExclusive(True)
        self.button_structured = QPushButton("Structured")
        self.button_structured.setCheckable(True)
        self.button_structured.setChecked(True)
        self.button_structured.setObjectName("segmentedButtonTop")
        self.button_raw = QPushButton("Hex View")
        self.button_raw.setCheckable(True)
        self.button_raw.setObjectName("segmentedButtonBottom")
        self.view_button_group.addButton(self.button_structured, 0)
        self.view_button_group.addButton(self.button_raw, 1)
        self.view_button_group.idClicked.connect(self.view_stack.setCurrentIndex)

        button_container = QFrame()
        button_container.setObjectName("segmentedButtonContainer")
        button_container_layout = QVBoxLayout(button_container)
        button_container_layout.setContentsMargins(0,0,0,0)
        button_container_layout.setSpacing(0)
        button_container_layout.addWidget(self.button_structured)
        button_container_layout.addWidget(self.button_raw)
        control_layout.addWidget(button_container)
        control_layout.addStretch()
        main_layout.addWidget(control_panel)

    def create_structured_table(self):
        table = QTableWidget()
        table.setObjectName("structuredTableView")

        font = QFont()
        font.setPointSize(12)
        table.setFont(font)

        table.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Expanding)
        table.setColumnCount(3)
        table.setHorizontalHeaderLabels(["Description", "Value", "Bytes"])
        table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        table.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)

        verticalHeader = table.verticalHeader()

        assert verticalHeader is not None, "No debería pasar esto"

        verticalHeader.setVisible(False)

        font_metrics = QFontMetrics(font)
        verticalHeader.setDefaultSectionSize(font_metrics.height() + 12)

        horizontalHeader = table.horizontalHeader()

        assert horizontalHeader is not None, "No debería pasar esto"

        horizontalHeader.setSectionResizeMode(0, QHeaderView.ResizeMode.Stretch)
        horizontalHeader.setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)
        horizontalHeader.setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)
        table.itemSelectionChanged.connect(self.on_selection_changed)
        return table

    def load_initial_data(self):
        try:
            self.structured_data = self.logic.get_structured_boot_sector_data()
            if not self.structured_data:
                print("No se recibieron datos estructurados del Boot Sector.")
                return

            raw_bytes = self.logic.get_raw_boot_sector_bytes()

            self.structured_table.setRowCount(len(self.structured_data))
            for row, field_data in enumerate(self.structured_data):
                self.structured_table.setItem(row, 0, QTableWidgetItem(field_data["description"]))
                self.structured_table.setItem(row, 1, QTableWidgetItem(str(field_data["value"])))

                offset = field_data["offset"]
                size = field_data["size"]
                range_str = f"{offset}" if size == 1 else f"{offset}-{offset + size - 1}"
                self.structured_table.setItem(row, 2, QTableWidgetItem(range_str))

            color_map = {}
            available_colors = [key for key in HexView.COLOR_PALETTE if key.startswith('color_')]
            num_colors = len(available_colors)

            if num_colors == 0:
                self.hex_view.set_data(raw_bytes, {})
                return

            for i, field_data in enumerate(self.structured_data):
                color_key_to_assign = available_colors[i % num_colors]

                offset = field_data["offset"]
                size = field_data["size"]

                for byte_pos in range(offset, offset + size):
                    color_map[byte_pos] = color_key_to_assign

            self.hex_view.set_data(raw_bytes, color_map)

        except Exception as e:
            print(f"Error en la capa de GUI al cargar datos del Boot Sector: {e}")

    def on_selection_changed(self):
        selected_items = self.structured_table.selectedItems()
        if not selected_items:
            return

        self.view_stack.setCurrentWidget(self.hex_view)
        self.button_raw.setChecked(True)

        selected_row = self.structured_table.row(selected_items[0])

        field_data = self.structured_data[selected_row]

        self.hex_view.highlight_range(field_data["offset"], field_data["size"])
