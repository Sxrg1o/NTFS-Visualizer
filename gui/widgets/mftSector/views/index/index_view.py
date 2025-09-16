from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QPushButton, QLabel, QSplitter,
                             QTreeView, QTextEdit, QFrame)
from PyQt6.QtCore import Qt, QModelIndex
from PyQt6.QtGui import QFont

from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry, IndexTreeDisplayNode
from .index_tree_model import IndexTreeModel

class IndexTreeView(QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.current_entry: MFTEntry | None = None
        self.tree_model: IndexTreeModel | None = None
        self._signal_connected = False
        self.setupUi()

    def setupUi(self):
        main_layout = QVBoxLayout(self)
        main_layout.setContentsMargins(0, 0, 0, 0)
        main_layout.setSpacing(10)

        top_bar = QFrame()
        top_bar_layout = QHBoxLayout(top_bar)
        top_bar_layout.setContentsMargins(0, 0, 0, 0)

        back_btn = QPushButton("← Regresar")
        back_btn.setObjectName("actionButton")
        back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        self.title_label = QLabel("Index Tree View")
        self.title_label.setObjectName("detailsTitle")

        top_bar_layout.addWidget(back_btn)
        top_bar_layout.addStretch()

        splitter = QSplitter(Qt.Orientation.Horizontal)

        self.tree_view = QTreeView()
        self.tree_view.setHeaderHidden(False)

        details_frame = QFrame()
        details_layout = QVBoxLayout(details_frame)
        details_label = QLabel("Node Details")
        details_label.setObjectName("panelHeader")
        self.details_view = QTextEdit()
        self.details_view.setReadOnly(True)
        self.details_view.setFont(QFont("Courier New", 10))
        details_layout.addWidget(details_label)
        details_layout.addWidget(self.details_view)

        splitter.addWidget(self.tree_view)
        splitter.addWidget(details_frame)
        splitter.setSizes([700, 300])

        main_layout.addWidget(top_bar)
        main_layout.addWidget(self.title_label)
        main_layout.addWidget(splitter, 1)

    def load_data(self, entry_data: MFTEntry, index_tree_root: IndexTreeDisplayNode):
        self.current_entry = entry_data
        self.title_label.setText(f"Index Tree for MFT Entry {entry_data.entry_number}: {entry_data.file_name}")
        self.details_view.clear()

        self.tree_model = IndexTreeModel(index_tree_root)
        self.tree_view.setModel(self.tree_model)

        if not self._signal_connected:
            self.tree_view.selectionModel().currentChanged.connect(self._on_node_selected)
            self._signal_connected = True

        root_model_index = self.tree_model.index(0, 0, QModelIndex())
        if root_model_index.isValid():
            self.tree_view.expand(root_model_index)

    def _on_node_selected(self, current: QModelIndex, previous: QModelIndex):
        if not current.isValid():
            self.details_view.clear()
            return

        node_data: IndexTreeDisplayNode = current.data(Qt.ItemDataRole.UserRole)

        if node_data:
            details_text = f"Type: {node_data.type_name}\n"
            details_text += "--------------------\n"
            for key, value in node_data.details.items():
                details_text += f"{key}: {value}\n"

            self.details_view.setText(details_text)
