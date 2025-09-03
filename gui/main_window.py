import sys
import os
from PyQt6.QtWidgets import QApplication, QMainWindow, QStackedWidget, QMessageBox
from PyQt6.QtCore import pyqtSlot
from PyQt6.QtGui import QCloseEvent

from logic.ntfs.handler import initialize_filesystem
from gui.widgets.menubar import MenuBar
from gui.widgets.welcome import WelcomeScreen
from gui.widgets.tabs import Tabs

class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()

        self.setWindowTitle("NTFS Visualizer")
        self.setGeometry(100, 100, 1200, 900)
        self.setFixedSize(1200, 900)

        self.stacked_widget = QStackedWidget()
        self.setCentralWidget(self.stacked_widget)

        self.context = None
        self.logic_handler = None

        self.tabs_screen = Tabs()
        self.welcome_screen = WelcomeScreen()

        self.stacked_widget.addWidget(self.welcome_screen)
        self.stacked_widget.addWidget(self.tabs_screen)

        self.menu_bar = MenuBar(self)
        self.menu_bar.connect_dark_theme()
        self.menu_bar.connect_light_theme()

        self.current_theme = "light"
        self.menu_bar.toggle_theme(self.current_theme)
        self.load_theme(self.current_theme)

        self.welcome_screen.image_selected.connect(self.load_image)

    @pyqtSlot(str)
    def load_image(self, file_path: str):
        """
        Este método se activa cuando la pantalla de bienvenida emite la señal.
        Orquesta la carga de la imagen a través del módulo de lógica.
        """
        print(f"MainWindow: Recibida señal para cargar imagen: {file_path}")

        handler = initialize_filesystem(file_path)

        if handler:
            self.logic_handler = handler
            self.context = handler.context

            self.tabs_screen.setup_views(self.logic_handler)
            self.stacked_widget.setCurrentWidget(self.tabs_screen)
        else:
            QMessageBox.critical(self, "Error de Carga",
                                    "No se pudo cargar o verificar la imagen.\n"
                                    "Asegúrese de que es una imagen NTFS válida.")

    def closeEvent(self, a0: QCloseEvent | None):
        if self.context:
            pass
        if a0:
            a0.accept()

    def load_theme(self, theme):
        self.current_theme = theme
        current_dir = os.path.dirname(os.path.abspath(__file__))
        css_path = os.path.join(current_dir, 'assets', 'styles.css')

        try:
            with open(css_path, 'r') as file:
                css_content = file.read()

            if theme == "dark":
                self.setStyleSheet("")
                self.setProperty("class", "dark")
            else:
                self.setStyleSheet("")
                self.setProperty("class", "")

            self.setStyleSheet(css_content)
            style = self.style()
            if style:
                style.unpolish(self)
                style.polish(self)
            self.update()

        except FileNotFoundError:
            print(f"Error finding CSS file at {css_path}")
        except Exception as e:
            print(f"Error loading theme: {str(e)}")

if __name__ == '__main__':
    app = QApplication(sys.argv)
    window = MainWindow()
    window.show()
    sys.exit(app.exec())
