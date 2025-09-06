from PyQt6.QtWidgets import QWidget, QVBoxLayout, QTabWidget, QLabel

from gui.widgets.bootSector.boot_sector import BootSectorTab
from gui.widgets.dataSector.data_area import DataAreaTab

class Tabs(QWidget):
    def __init__(self):
        super().__init__()

        self.tab_widget = QTabWidget()
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.addWidget(self.tab_widget)
        self.data_area_loaded = False

    def setup_views(self, logic_handler):
        self.tab_widget.clear()

        # BootSector
        self.boot_sector_view = BootSectorTab(logic_handler)
        self.tab_widget.addTab(self.boot_sector_view, "Boot Sector")

        # MFT
        # mft_view = MFTTab(logic_handler)
        # mft_view.load_initial_data()
        # self.tab_widget.addTab(mft_view, "MFT")

        # DataArea
        self.data_area_view = DataAreaTab(logic_handler)
        self.tab_widget.addTab(self.data_area_view, "Data Area")

        self.tab_widget.addTab(QLabel("Contenido de la MFT irá aquí."), "MFT")

        self.tab_widget.currentChanged.connect(self.on_tab_changed)

    def on_tab_changed(self, index: int):
        if self.tab_widget.widget(index) == self.data_area_view and not self.data_area_loaded:
            self.data_area_view.load_initial_data()
            self.data_area_loaded = True
