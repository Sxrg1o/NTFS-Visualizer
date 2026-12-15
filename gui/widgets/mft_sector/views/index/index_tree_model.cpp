#include "widgets/mft_sector/views/index/index_tree_model.h"

#include "theme/theme.h"

#include <QBrush>
#include <QColor>

#include "utils/format.h"

using logic::IndexTreeDisplayNode;

IndexTreeModel::IndexTreeModel(std::shared_ptr<IndexTreeDisplayNode> root, QObject* parent)
    : QAbstractItemModel(parent), root_(std::move(root)) {}

const IndexTreeDisplayNode* IndexTreeModel::nodeFrom(const QModelIndex& index) {
    return index.isValid() ? static_cast<const IndexTreeDisplayNode*>(index.internalPointer()) : nullptr;
}

QModelIndex IndexTreeModel::index(int row, int column, const QModelIndex& parent) const {
    if (!hasIndex(row, column, parent)) return {};
    if (!parent.isValid()) return createIndex(row, column, root_.get());
    const IndexTreeDisplayNode* parent_node = nodeFrom(parent);
    return createIndex(row, column, parent_node->children[static_cast<size_t>(row)].get());
}

QModelIndex IndexTreeModel::parent(const QModelIndex& child) const {
    const IndexTreeDisplayNode* node = nodeFrom(child);
    if (!node || !node->parent) return {};
    const IndexTreeDisplayNode* parent_node = node->parent;
    return createIndex(parent_node->row(), 0, const_cast<IndexTreeDisplayNode*>(parent_node));
}

int IndexTreeModel::rowCount(const QModelIndex& parent) const {
    if (parent.column() > 0) return 0;
    if (!parent.isValid()) return root_ ? 1 : 0;
    return static_cast<int>(nodeFrom(parent)->children.size());
}

int IndexTreeModel::columnCount(const QModelIndex&) const { return 4; }

QVariant IndexTreeModel::headerData(int section, Qt::Orientation orientation, int role) const {
    static const char* headers[] = {"Name / Entry", "Type", "Entry Size", "Key Size"};
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section >= 0 && section < 4) return tr(headers[section]);
    return {};
}

QVariant IndexTreeModel::data(const QModelIndex& index, int role) const {
    const IndexTreeDisplayNode* node = nodeFrom(index);
    if (!node) return {};
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case 0: return fmt::qs(node->display_text);
            case 1: return fmt::qs(node->type_name);
            case 2: return fmt::qs(node->entry_length);
            case 3: return fmt::qs(node->stream_length);
        }
    }
    if (role == Qt::ForegroundRole && index.column() == 0) {
        if (node->type_name == "NODE") return QBrush(Theme::colors().accent);
        if (node->type_name == "ROOT") return QBrush(Theme::colors().blue);
    }
    return {};
}
