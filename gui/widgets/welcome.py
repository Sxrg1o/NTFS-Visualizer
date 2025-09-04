from PyQt6 import QtCore, QtGui, QtWidgets

class WelcomeScreen(QtWidgets.QWidget):

    image_selected = QtCore.pyqtSignal(str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setAcceptDrops(True)
        self.setupUi()

    def setupUi(self):
        main_layout = QtWidgets.QVBoxLayout(self)
        main_layout.setContentsMargins(50, 50, 50, 50)

        main_layout.addStretch(1)

        self.title_label = QtWidgets.QLabel("Welcome!")
        self.title_label.setObjectName("welcomeTitle")
        self.title_label.setAlignment(QtCore.Qt.AlignmentFlag.AlignCenter)
        main_layout.addWidget(self.title_label)

        self.subtitle_label = QtWidgets.QLabel(
            "To start, select File > Open or drag an NTFS image anywhere on this screen"
        )
        self.subtitle_label.setObjectName("welcomeSubtitle")
        self.subtitle_label.setAlignment(QtCore.Qt.AlignmentFlag.AlignCenter)
        main_layout.addWidget(self.subtitle_label)

        main_layout.addSpacing(40)

        self.drop_zone = QtWidgets.QFrame()
        self.drop_zone.setObjectName("dropZoneFrame")
        self.drop_zone.setMinimumSize(450, 250)
        self.drop_zone.setMaximumSize(600, 300)

        drop_zone_layout = QtWidgets.QVBoxLayout(self.drop_zone)
        drop_zone_layout.setAlignment(QtCore.Qt.AlignmentFlag.AlignCenter)

        icon_label = QtWidgets.QLabel()
        style = self.style()
        if style:
            icon = style.standardIcon(QtWidgets.QStyle.StandardPixmap.SP_DriveHDIcon)
            icon_label.setPixmap(icon.pixmap(80, 80))
        icon_label.setAlignment(QtCore.Qt.AlignmentFlag.AlignCenter)
        icon_label.setObjectName("dropZoneLabel")

        drop_zone_layout.addStretch(1)
        drop_zone_layout.addWidget(icon_label)
        label1 = QtWidgets.QLabel("Drag your NTFS image here")
        label1.setAlignment(QtCore.Qt.AlignmentFlag.AlignCenter)
        label1.setObjectName("dropZoneLabel")
        drop_zone_layout.addWidget(label1)
        label2 = QtWidgets.QLabel("or")
        label2.setAlignment(QtCore.Qt.AlignmentFlag.AlignCenter)
        label2.setObjectName("dropZoneLabel")
        drop_zone_layout.addWidget(label2)

        self.examine_button = QtWidgets.QPushButton("Examine...")
        self.examine_button.setObjectName("primaryButton")
        self.examine_button.setCursor(QtGui.QCursor(QtCore.Qt.CursorShape.PointingHandCursor))
        self.examine_button.clicked.connect(self.open_file_dialog)
        drop_zone_layout.addWidget(self.examine_button)
        drop_zone_layout.addStretch(1)

        h_layout_for_drop = QtWidgets.QHBoxLayout()
        h_layout_for_drop.addStretch(1)
        h_layout_for_drop.addWidget(self.drop_zone)
        h_layout_for_drop.addStretch(1)
        main_layout.addLayout(h_layout_for_drop)

        main_layout.addStretch(2)

    def open_file_dialog(self):
        file_path, _ = QtWidgets.QFileDialog.getOpenFileName(
            self,
            "Select NTFS Image",
            "",
            "Disk Images (*.img *.dd *.bin);;All Files (*)"
        )
        if file_path:
            self.image_selected.emit(file_path)

    def dragEnterEvent(self, a0: QtGui.QDragEnterEvent | None):
        if a0 is None:
            return
        mimeData = a0.mimeData()
        if mimeData and mimeData.hasUrls():
            a0.acceptProposedAction()
            self.drop_zone.setProperty("dragging", True)
            style = self.drop_zone.style()
            if style:
                style.polish(self.drop_zone)
        else:
            a0.ignore()

    def dragLeaveEvent(self, a0: QtGui.QDragLeaveEvent | None):
        if a0 is None:
            return
        self.drop_zone.setProperty("dragging", False)
        style = self.drop_zone.style()
        if style:
            style.polish(self.drop_zone)

    def dropEvent(self, a0: QtGui.QDropEvent | None):
        if a0 is None:
            return
        self.drop_zone.setProperty("dragging", False)
        style = self.drop_zone.style()
        if style:
            style.polish(self.drop_zone)

        mimeData = a0.mimeData()
        if mimeData:
            urls = mimeData.urls()
            if urls:
                file_path = urls[0].toLocalFile()
                if file_path and not QtCore.QDir(file_path).exists():
                        self.image_selected.emit(file_path)
