#include "widgets/dir_tab/dir_tab.h"

#include <QHBoxLayout>
#include <QSplitter>

#include "logic/fat_handler.h"
#include "widgets/common/cluster_hex_dialog.h"
#include "widgets/dir_tab/dir_entry_panel.h"
#include "widgets/dir_tab/dir_tree_panel.h"

DirTab::DirTab(std::shared_ptr<logic::FATHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* layout = new QHBoxLayout(this);
    auto* splitter = new QSplitter(Qt::Horizontal, this);
    tree_panel_ = new DirTreePanel(logic_, splitter);
    entry_panel_ = new DirEntryPanel(splitter);
    splitter->setSizes({400, 700});
    layout->addWidget(splitter);

    connect(tree_panel_, &DirTreePanel::entrySelected, this, [this](uint32_t dir_cluster, uint32_t index) {
        entry_panel_->showLayout(logic_->get_dir_entry_layout(dir_cluster, index));
    });
    connect(tree_panel_, &DirTreePanel::selectionCleared, entry_panel_, &DirEntryPanel::clearDetails);
    connect(entry_panel_, &DirEntryPanel::rawRequested, this,
            [this](uint32_t cluster) { showClusterHexDialog(this, *logic_, cluster); });

    tree_panel_->loadInitialData();
}
