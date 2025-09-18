from PyQt6.QtCore import QAbstractItemModel, QModelIndex, Qt
from logic.ntfs.models import IndexTreeDisplayNode

class IndexTreeModel(QAbstractItemModel):
    def __init__(self, root_node: IndexTreeDisplayNode | None, parent=None):
        super().__init__(parent)
        self._root_node = root_node

    def columnCount(self, parent: QModelIndex = QModelIndex()) -> int:
        return 4

    def rowCount(self, parent: QModelIndex = QModelIndex()) -> int:
        if not parent.isValid():
            return 1 if self._root_node else 0

        parent_node: IndexTreeDisplayNode = parent.internalPointer()
        return len(parent_node.children)

    def index(self, row: int, column: int, parent: QModelIndex = QModelIndex()) -> QModelIndex:
        if not self.hasIndex(row, column, parent):
            return QModelIndex()

        if not parent.isValid():
            return self.createIndex(row, column, self._root_node)

        parent_node: IndexTreeDisplayNode = parent.internalPointer()
        child_node = parent_node.children[row]
        return self.createIndex(row, column, child_node)

    def parent(self, child: QModelIndex) -> QModelIndex:    #type: ignore
        if not child.isValid():
            return QModelIndex()

        child_node: IndexTreeDisplayNode = child.internalPointer()
        parent_node = child_node.parent

        if parent_node is None:
            return QModelIndex()

        grandparent_node = parent_node.parent
        if grandparent_node is None:
            return self.createIndex(0, 0, parent_node)

        try:
            row = grandparent_node.children.index(parent_node)
            return self.createIndex(row, 0, parent_node)
        except ValueError:
            return QModelIndex()

    def headerData(self, section: int, orientation: Qt.Orientation, role: int = Qt.ItemDataRole.DisplayRole):
        if orientation == Qt.Orientation.Horizontal and role == Qt.ItemDataRole.DisplayRole:
            headers = ["Name / Entry", "Type", "Size Entry", "Size Stream"]
            return headers[section]
        return None

    def data(self, index: QModelIndex, role: int = Qt.ItemDataRole.DisplayRole):
        if not index.isValid():
            return None
        node: IndexTreeDisplayNode = index.internalPointer()
        if role == Qt.ItemDataRole.DisplayRole:
            col = index.column()
            if col == 0:
                return node.display_text
            elif col == 1:
                return node.type_name
            elif col == 2:
                vcn = node.details.get("Entry Length")
                return str(vcn) if vcn is not None else "N/A"
            elif col == 3:
                size = node.details.get("Stream Length") or node.details.get("Size", 0)
                return f"{size} B"
        if role == Qt.ItemDataRole.UserRole:
            return node
        return None
