import sys
import os
from PyQt6.QtWidgets import QApplication, QMainWindow, QStackedWidget, QMessageBox
from PyQt6.QtCore import pyqtSlot, QPropertyAnimation, QEasingCurve, QParallelAnimationGroup
from PyQt6.QtGui import QCloseEvent
from utils.threading import ThreadPoolManager
from gui.widgets.common.loading_screen import LoadingScreen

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
        self.thread_manager = ThreadPoolManager.instance()

        self.tabs_screen = Tabs()
        self.welcome_screen = WelcomeScreen()
        self.loading_screen = LoadingScreen()

        self.stacked_widget.addWidget(self.welcome_screen)
        self.stacked_widget.addWidget(self.tabs_screen)
        self.stacked_widget.addWidget(self.loading_screen)

        self.menu_bar = MenuBar(self)
        self.menu_bar.connect_dark_theme()
        self.menu_bar.connect_light_theme()

        self.current_theme = "light"
        self.menu_bar.toggle_theme(self.current_theme)
        self.load_theme(self.current_theme)

        self.welcome_screen.image_selected.connect(self.start_image_load_process)

    def _load_task(self, file_path: str, progress_callback=None):
        print("THREAD: Iniciando carga de sistema de archivos...")
        handler = initialize_filesystem(file_path)

        if not handler:
            raise RuntimeError(f"Failed to initialize filesystem for {file_path}")

        print("THREAD: Carga de sistema de archivos completa. Handler creado.")
        return handler

    @pyqtSlot(str)
    def start_image_load_process(self, file_path: str):
        self.stacked_widget.setCurrentWidget(self.loading_screen)

        worker = self.thread_manager.submit_task(self._load_task, file_path)

        worker.signals.result.connect(self._on_load_successful)
        worker.signals.error.connect(self._on_load_error)


    def _on_load_successful(self, handler):
        print("MAIN: El hilo de carga terminó. Configurando vistas...")
        self.logic_handler = handler
        self.context = handler.context

        self.tabs_screen.setup_views(self.logic_handler)

        self.transition_to_widget(self.tabs_screen)

    def _on_load_error(self, error_tuple):
        print(f"MAIN: El hilo de carga falló. Error: {error_tuple[1]}")
        QMessageBox.critical(self, "Loading Error",
                                    f"Could not load or verify the image.\nError: {error_tuple[1]}")

        self.stacked_widget.setCurrentWidget(self.welcome_screen)

    def transition_to_widget(self, target_widget):
        current_widget = self.stacked_widget.currentWidget()

        self.fade_out = QPropertyAnimation(current_widget, b"windowOpacity")
        self.fade_out.setDuration(300)
        self.fade_out.setStartValue(1.0)
        self.fade_out.setEndValue(0.0)
        self.fade_out.setEasingCurve(QEasingCurve.Type.InOutQuad)

        self.fade_in = QPropertyAnimation(target_widget, b"windowOpacity")
        self.fade_in.setDuration(300)
        self.fade_in.setStartValue(0.0)
        self.fade_in.setEndValue(1.0)
        self.fade_in.setEasingCurve(QEasingCurve.Type.InOutQuad)

        self.animation_group = QParallelAnimationGroup()
        self.animation_group.addAnimation(self.fade_out)
        self.animation_group.addAnimation(self.fade_in)

        def on_animation_finished():
            if current_widget:
                current_widget.setGraphicsEffect(None)
                current_widget.setProperty("windowOpacity", 1.0)

        self.animation_group.finished.connect(on_animation_finished)

        self.stacked_widget.setCurrentWidget(target_widget)

        self.animation_group.start()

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
                self.setProperty("class", "dark")
            else:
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
