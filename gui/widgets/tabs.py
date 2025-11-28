from PyQt6.QtWidgets import QWidget, QVBoxLayout, QTabWidget

from gui.widgets.bootSector.boot_sector import BootSectorTab
from gui.widgets.dataSector.data_area import DataAreaTab
from gui.widgets.mftSector.mft_tab import MFTTab

class Tabs(QWidget):
    def __init__(self):
        super().__init__()

        self.tab_widget = QTabWidget()
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.addWidget(self.tab_widget)
        self.data_area_loaded = False
        self.mft_loaded = False

    def setup_views(self, logic_handler):
        self.tab_widget.clear()

        self.data_area_loaded = False
        self.mft_loaded = False

        # BootSector
        self.boot_sector_view = BootSectorTab(logic_handler)
        self.tab_widget.addTab(self.boot_sector_view, "Boot Sector")

        # MFT
        self.mft_view = MFTTab(logic_handler)
        self.tab_widget.addTab(self.mft_view, "MFT")

        # DataArea
        self.data_area_view = DataAreaTab(logic_handler)
        self.tab_widget.addTab(self.data_area_view, "Data Area")

        self.tab_widget.currentChanged.connect(self.on_tab_changed)

    def on_tab_changed(self, index: int):
        if self.tab_widget.widget(index) == self.data_area_view and not self.data_area_loaded:
            self.data_area_view.load_initial_data()
            self.data_area_loaded = True
        if self.tab_widget.widget(index) == self.mft_view and not self.mft_loaded:
            self.mft_loaded = True
