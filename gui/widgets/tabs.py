from PyQt6.QtWidgets import QWidget, QVBoxLayout, QTabWidget, QLabel

from gui.widgets.bootSector.boot_sector import BootSectorTab

class Tabs(QWidget):
    def __init__(self):
        super().__init__()

        self.tab_widget = QTabWidget()
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.addWidget(self.tab_widget)

    def setup_views(self, logic_handler):
        """
        Este método crea y añade todas las pestañas con sus vistas específicas.
        MainWindow lo llama DESPUÉS de que la imagen ha sido cargada.
        """
        self.tab_widget.clear()

        # BootSector
        boot_sector_view = BootSectorTab(logic_handler)
        self.tab_widget.addTab(boot_sector_view, "Boot Sector")

        # MFT
        # mft_view = MFTTab(logic_handler)
        # mft_view.load_initial_data()
        # self.tab_widget.addTab(mft_view, "MFT")

        # DataArea
        # data_area_view = DataAreaTab(logic_handler)
        # data_area_view.load_initial_data()
        # self.tab_widget.addTab(data_area_view, "Data Area")

        self.tab_widget.addTab(QLabel("Contenido de la MFT irá aquí."), "MFT")
        self.tab_widget.addTab(QLabel("Mapa de Clústeres irá aquí."), "Data Area")
