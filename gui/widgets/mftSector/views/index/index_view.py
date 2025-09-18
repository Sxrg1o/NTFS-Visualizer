from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QPushButton, QLabel, QSplitter,
                             QTreeView, QFrame, QFormLayout, QTableWidget, QHeaderView,
                             QScrollArea, QTableWidgetItem)
from PyQt6.QtCore import Qt, QModelIndex
from PyQt6.QtGui import QFont

from gui.utils.signals import app_signals
from logic.ntfs.models import MFTEntry, IndexTreeDisplayNode
from .node_visualizer import NodeVisualizerWidget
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

        back_btn = QPushButton("← Back")
        back_btn.setObjectName("actionButton")
        back_btn.clicked.connect(app_signals.return_to_mft_main_view.emit)

        self.title_label = QLabel("Tree View")
        self.title_label.setObjectName("detailsTitle")

        top_bar_layout.addWidget(back_btn)
        top_bar_layout.addStretch()

        splitter = QSplitter(Qt.Orientation.Horizontal)

        self.tree_view = QTreeView()
        self.tree_view.setHeaderHidden(False)
        self.tree_view.setAlternatingRowColors(False)
        self.tree_view.collapsed.connect(self._resize_name_column)
        self.tree_view.expanded.connect(self._resize_name_column)

        header = self.tree_view.header()
        if header:
            header.setSectionResizeMode(QHeaderView.ResizeMode.ResizeToContents)
            header.setStretchLastSection(True)

        details_scroll = QScrollArea()
        details_scroll.setWidgetResizable(True)
        details_scroll.setObjectName("detailsPanel")

        details_container = QWidget()
        details_layout = QVBoxLayout(details_container)

        self.help_label = QLabel("Select a node to see detailed view")
        self.help_label.setWordWrap(True)
        self.help_label.setObjectName("helpPanel")

        self.node_visualizer = NodeVisualizerWidget()

        self.general_info_label = QLabel("General Information")
        self.general_info_label.setObjectName("panelHeader")
        self.general_info_layout = QFormLayout()

        details_layout.addWidget(self.help_label)
        details_layout.addWidget(self.node_visualizer)
        details_layout.addWidget(self.general_info_label)
        details_layout.addLayout(self.general_info_layout)
        details_layout.addStretch()
        details_scroll.setWidget(details_container)

        splitter.addWidget(self.tree_view)
        splitter.addWidget(details_scroll)
        splitter.setSizes([700, 400])

        main_layout.addWidget(top_bar)
        main_layout.addWidget(self.title_label)
        main_layout.addWidget(splitter, 1)

    def _resize_name_column(self):
        self.tree_view.resizeColumnToContents(0)

    def load_data(self, entry_data: MFTEntry, index_tree_root: IndexTreeDisplayNode):
        self.current_entry = entry_data
        breadcrumb = f"MFT: {entry_data.entry_number} ({entry_data.file_name})"
        self.title_label.setText(breadcrumb)

        self._on_node_selected(QModelIndex(), QModelIndex())

        self.tree_model = IndexTreeModel(index_tree_root)
        self.tree_view.setModel(self.tree_model)

        selectionModel = self.tree_view.selectionModel()
        assert selectionModel is not None

        if not self._signal_connected:
            selectionModel.currentChanged.connect(self._on_node_selected)
            self._signal_connected = True

        root_model_index = self.tree_model.index(0, 0, QModelIndex())
        if root_model_index.isValid():
            self.tree_view.expand(root_model_index)
            selectionModel.setCurrentIndex(root_model_index, selectionModel.SelectionFlag.ClearAndSelect)

    def _on_node_selected(self, current: QModelIndex, previous: QModelIndex):
        while self.general_info_layout.rowCount() > 0:
            self.general_info_layout.removeRow(0)
        self.help_label.setText("Select a node to see detailed view")
        self.node_visualizer.set_node_data(None)
        self.general_info_label.hide()

        if not current.isValid():
            return

        node_data: IndexTreeDisplayNode = current.data(Qt.ItemDataRole.UserRole)
        if not node_data:
            return

        self.help_label.setText(f"ⓘ This is a '{node_data.type_name}' type node.")
        self.node_visualizer.set_node_data(node_data)

        self.general_info_label.show()
        details_to_show = {k: v for k, v in node_data.details.items() if not isinstance(v, list)}
        for key, value in details_to_show.items():
            value_label = QLabel(str(value))
            value_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
            self.general_info_layout.addRow(f"{key}:", value_label)
