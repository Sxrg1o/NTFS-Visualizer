#include "widgets/mft_sector/views/index/index_view.h"

#include <QFormLayout>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTreeView>
#include <QVBoxLayout>

#include "utils/format.h"
#include "widgets/mft_sector/views/index/index_tree_model.h"
#include "widgets/mft_sector/views/index/node_visualizer.h"

namespace {

QString helpFor(const std::string& type) {
    if (type == "ROOT") return QObject::tr("ⓘ ROOT: the $INDEX_ROOT attribute. It is always resident in the MFT entry and holds the top node of the B-tree.");
    if (type == "NODE") return QObject::tr("ⓘ NODE: a list of index entries. The root node lives in $INDEX_ROOT; the others are INDX records stored in $INDEX_ALLOCATION and addressed by VCN.");
    return QObject::tr("ⓘ ENTRY: one key of the B-tree (for directories, a copy of the file's $FILE_NAME). Entries flagged HAS CHILD point to the node with smaller keys; the last entry of each node only marks the end.");
}

} // namespace

IndexTreeView::IndexTreeView(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* top = new QHBoxLayout();
    auto* back = new QPushButton(tr("← Back"), this);
    back->setObjectName("actionButton");
    connect(back, &QPushButton::clicked, this, &IndexTreeView::backRequested);
    top->addWidget(back);
    top->addStretch();

    title_ = new QLabel(tr("Tree View"), this);
    title_->setObjectName("detailsTitle");

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    tree_view_ = new QTreeView(splitter);
    tree_view_->setUniformRowHeights(true);
    tree_view_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tree_view_->header()->setStretchLastSection(true);
    connect(tree_view_, &QTreeView::expanded, this, [this] { tree_view_->resizeColumnToContents(0); });
    connect(tree_view_, &QTreeView::collapsed, this, [this] { tree_view_->resizeColumnToContents(0); });

    auto* details_scroll = new QScrollArea(splitter);
    details_scroll->setWidgetResizable(true);
    details_scroll->setObjectName("detailsPanel");
    auto* details = new QWidget();
    auto* details_layout = new QVBoxLayout(details);

    help_label_ = new QLabel(tr("Select a node to see detailed view"), details);
    help_label_->setWordWrap(true);
    help_label_->setObjectName("helpPanel");
    node_visualizer_ = new NodeVisualizerWidget(details);
    general_info_label_ = new QLabel(tr("General Information"), details);
    general_info_label_->setObjectName("panelHeader");
    general_info_layout_ = new QFormLayout();
    open_entry_btn_ = new QPushButton(tr("Open referenced MFT entry →"), details);
    open_entry_btn_->setObjectName("actionButton");
    open_entry_btn_->hide();
    connect(open_entry_btn_, &QPushButton::clicked, this, [this] { emit entryRequested(selected_reference_); });
    open_sds_btn_ = new QPushButton(tr("View descriptor in $SDS →"), details);
    open_sds_btn_->setObjectName("actionButton");
    open_sds_btn_->hide();
    connect(open_sds_btn_, &QPushButton::clicked, this, [this] { emit securityEntryRequested(selected_security_id_); });

    details_layout->addWidget(help_label_);
    details_layout->addWidget(node_visualizer_);
    details_layout->addWidget(general_info_label_);
    details_layout->addLayout(general_info_layout_);
    details_layout->addWidget(open_entry_btn_);
    details_layout->addWidget(open_sds_btn_);
    details_layout->addStretch();
    details_scroll->setWidget(details);

    splitter->addWidget(tree_view_);
    splitter->addWidget(details_scroll);
    splitter->setSizes({700, 400});

    layout->addLayout(top);
    layout->addWidget(title_);
    layout->addWidget(splitter, 1);
}

void IndexTreeView::loadData(const logic::MFTEntrySummary& entry, std::shared_ptr<logic::IndexTreeDisplayNode> root) {
    title_->setText(tr("MFT: %1 (%2)").arg(entry.entry_number).arg(fmt::qs(entry.file_name)));
    onNodeSelected(QModelIndex());

    IndexTreeModel* old_model = model_;
    model_ = new IndexTreeModel(std::move(root), this);
    tree_view_->setModel(model_);
    delete old_model;

    connect(tree_view_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& current, const QModelIndex&) { onNodeSelected(current); });

    const QModelIndex root_index = model_->index(0, 0);
    if (root_index.isValid()) {
        tree_view_->expand(root_index);
        tree_view_->expand(model_->index(0, 0, root_index));   // Root node
        tree_view_->selectionModel()->setCurrentIndex(root_index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    tree_view_->resizeColumnToContents(0);
}

void IndexTreeView::onNodeSelected(const QModelIndex& current) {
    while (general_info_layout_->rowCount() > 0) general_info_layout_->removeRow(0);
    help_label_->setText(tr("Select a node to see detailed view"));
    node_visualizer_->setNodeData(nullptr);
    general_info_label_->hide();
    open_entry_btn_->hide();
    open_sds_btn_->hide();

    const logic::IndexTreeDisplayNode* node = IndexTreeModel::nodeFrom(current);
    if (!node) return;

    help_label_->setText(helpFor(node->type_name));
    node_visualizer_->setNodeData(node);
    general_info_label_->show();
    for (const auto& [key, value] : node->details) {
        auto* label = new QLabel(fmt::qs(value));
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        general_info_layout_->addRow(fmt::qs(key) + ":", label);
    }
    if (node->file_reference >= 0) {
        selected_reference_ = static_cast<uint64_t>(node->file_reference);
        open_entry_btn_->setText(tr("Open MFT entry %1 →").arg(selected_reference_));
        open_entry_btn_->show();
    }
    if (node->security_id >= 0) {
        selected_security_id_ = static_cast<uint32_t>(node->security_id);
        open_sds_btn_->setText(tr("View descriptor %1 in $SDS →").arg(selected_security_id_));
        open_sds_btn_->show();
    }
}
