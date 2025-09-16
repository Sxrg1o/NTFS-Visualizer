from PyQt6.QtCore import QAbstractItemModel, QModelIndex, Qt
from logic.ntfs.models import IndexTreeDisplayNode

class IndexTreeModel(QAbstractItemModel):
    def __init__(self, root_node: IndexTreeDisplayNode | None, parent=None):
        super().__init__(parent)
        self._root_node = root_node

    def rowCount(self, parent: QModelIndex = QModelIndex()) -> int:
        if not parent.isValid():
            return 1 if self._root_node else 0

        parent_node: IndexTreeDisplayNode = parent.internalPointer()
        return len(parent_node.children)

    def columnCount(self, parent: QModelIndex = QModelIndex()) -> int:
        return 1

    def data(self, index: QModelIndex, role: int = Qt.ItemDataRole.DisplayRole):
        if not index.isValid():
            return None

        if role == Qt.ItemDataRole.DisplayRole:
            node: IndexTreeDisplayNode = index.internalPointer()
            return node.display_text

        if role == Qt.ItemDataRole.UserRole:
            return index.internalPointer()

        return None

    def headerData(self, section: int, orientation: Qt.Orientation, role: int = Qt.ItemDataRole.DisplayRole):
        if orientation == Qt.Orientation.Horizontal and role == Qt.ItemDataRole.DisplayRole:
            if section == 0:
                return "Index Structure"
        return None

    def parent(self, child_index: QModelIndex) -> QModelIndex:
        if not child_index.isValid():
            return QModelIndex()

        child_node: IndexTreeDisplayNode = child_index.internalPointer()
        parent_node = child_node.parent

        if parent_node is None or parent_node == self._root_node:
            return QModelIndex()

        grandparent_node = parent_node.parent
        if grandparent_node is None:
            return self.createIndex(0, 0, self._root_node)

        try:
            row = grandparent_node.children.index(parent_node)
            return self.createIndex(row, 0, parent_node)
        except ValueError:
            return QModelIndex()

    def index(self, row: int, column: int, parent_index: QModelIndex = QModelIndex()) -> QModelIndex:
        if not self.hasIndex(row, column, parent_index):
            return QModelIndex()

        if not parent_index.isValid():
            parent_node = self._root_node
        else:
            parent_node: IndexTreeDisplayNode = parent_index.internalPointer()

        if parent_node and row < len(parent_node.children):
            child_node = parent_node.children[row]
            return self.createIndex(row, column, child_node)

        return QModelIndex()
