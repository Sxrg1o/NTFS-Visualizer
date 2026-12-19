#include "widgets/dir_tab/dir_tree_panel.h"

#include <QHeaderView>
#include <QLabel>
#include <QStyle>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include "logic/fat_handler.h"
#include "theme/theme.h"
#include "utils/format.h"

namespace {

enum Column { NameColumn, SizeColumn, ModifiedColumn, ColumnCount };

enum class Kind { File, Directory, Deleted, Special };     // Special are volume label, "." and ".."

constexpr int KindRole = Qt::UserRole;
constexpr int DirClusterRole = Qt::UserRole + 1;
constexpr int IndexRole = Qt::UserRole + 2;
constexpr int FirstClusterRole = Qt::UserRole + 3;
constexpr int IsDirectoryRole = Qt::UserRole + 4;

bool isOpenAbove(const QTreeWidgetItem* parent, uint32_t cluster) {
    for (; parent; parent = parent->parent()) {
        if (parent->data(NameColumn, FirstClusterRole).toUInt() == cluster) return true;
    }
    return false;
}

} // namespace

DirTreePanel::DirTreePanel(std::shared_ptr<logic::FATHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* header = new QLabel(tr("DIRECTORY TREE"), this);
    header->setObjectName("panelHeader");

    tree_ = new QTreeWidget(this);
    tree_->setColumnCount(ColumnCount);
    tree_->setHeaderLabels({tr("Name"), tr("Size"), tr("Modified")});
    tree_->setUniformRowHeights(true);
    tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    const QFontMetrics metrics = tree_->fontMetrics();
    tree_->header()->setSectionResizeMode(SizeColumn, QHeaderView::Fixed);
    tree_->header()->setSectionResizeMode(ModifiedColumn, QHeaderView::Fixed);
    tree_->setColumnWidth(SizeColumn, metrics.horizontalAdvance("0000.00 KB") + 12);
    tree_->setColumnWidth(ModifiedColumn, metrics.horizontalAdvance("0000-00-00 00:00:00") + 24);
    for (int column : {SizeColumn, ModifiedColumn}) {
        tree_->headerItem()->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
    }

    layout->addWidget(header);
    layout->addWidget(tree_);

    connect(tree_, &QTreeWidget::itemExpanded, this, &DirTreePanel::onItemExpanded);
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, &DirTreePanel::onSelectionChanged);
    connect(&Theme::instance(), &Theme::changed, this, &DirTreePanel::applyThemeColors);
}

void DirTreePanel::loadInitialData() {
    tree_->clear();
    loadDirectory(tree_->invisibleRootItem(), 0);
}

void DirTreePanel::loadDirectory(QTreeWidgetItem* parent, uint32_t cluster) {
    QList<QTreeWidgetItem*> items;
    for (const logic::DirEntrySummary& entry : logic_->list_directory(cluster)) {
        QTreeWidgetItem* item = createItem(entry, cluster);
        const bool expandable = static_cast<Kind>(item->data(NameColumn, KindRole).toInt()) == Kind::Directory &&
                                entry.first_cluster != 0 && !isOpenAbove(parent, entry.first_cluster);
        item->setChildIndicatorPolicy(expandable ? QTreeWidgetItem::ShowIndicator : QTreeWidgetItem::DontShowIndicator);
        items.append(item);
    }
    parent->addChildren(items);
}

QTreeWidgetItem* DirTreePanel::createItem(const logic::DirEntrySummary& entry, uint32_t dir_cluster) const {
    const bool is_dot = entry.name == "." || entry.name == "..";
    Kind kind = Kind::File;
    if (entry.is_deleted) kind = Kind::Deleted;
    else if (entry.is_volume_label || is_dot) kind = Kind::Special;
    else if (entry.is_directory) kind = Kind::Directory;

    auto* item = new QTreeWidgetItem();
    item->setText(NameColumn, fmt::qs(entry.name));
    item->setToolTip(NameColumn, entry.is_deleted ? tr("%1 (deleted)").arg(fmt::qs(entry.name)) : fmt::qs(entry.name));
    if (!entry.is_directory && !entry.is_volume_label) item->setText(SizeColumn, fmt::formatBytes(entry.size));
    item->setText(ModifiedColumn, fmt::qs(entry.modified));
    for (int column : {SizeColumn, ModifiedColumn}) item->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
    item->setData(NameColumn, KindRole, static_cast<int>(kind));
    item->setData(NameColumn, DirClusterRole, dir_cluster);
    item->setData(NameColumn, IndexRole, entry.index);
    item->setData(NameColumn, FirstClusterRole, entry.first_cluster);
    item->setData(NameColumn, IsDirectoryRole, entry.is_directory);
    colorItem(item);
    return item;
}

void DirTreePanel::colorItem(QTreeWidgetItem* item) const {
    const Theme::Colors& theme = Theme::colors();
    const Kind kind = static_cast<Kind>(item->data(NameColumn, KindRole).toInt());
    QColor color = theme.text;
    if (kind == Kind::Deleted) color = theme.red;
    else if (kind == Kind::Special) color = theme.muted;

    item->setForeground(NameColumn, color);
    item->setForeground(SizeColumn, theme.muted);
    item->setForeground(ModifiedColumn, theme.muted);
    const bool is_directory = item->data(NameColumn, IsDirectoryRole).toBool();
    const QIcon icon = style()->standardIcon(is_directory ? QStyle::SP_DirIcon : QStyle::SP_FileIcon);
    item->setIcon(NameColumn, fmt::recolorIcon(icon, kind == Kind::Directory ? theme.accent : color));
}

void DirTreePanel::onItemExpanded(QTreeWidgetItem* item) {
    if (item->childCount() > 0 || item->childIndicatorPolicy() != QTreeWidgetItem::ShowIndicator) return;
    loadDirectory(item, item->data(NameColumn, FirstClusterRole).toUInt());
    if (item->childCount() == 0) item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
}

void DirTreePanel::onSelectionChanged() {
    const auto items = tree_->selectedItems();
    if (items.isEmpty()) {
        emit selectionCleared();
        return;
    }
    emit entrySelected(items.first()->data(NameColumn, DirClusterRole).toUInt(),
                       items.first()->data(NameColumn, IndexRole).toUInt());
}

void DirTreePanel::applyThemeColors() {
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) colorItem(*it);
}
