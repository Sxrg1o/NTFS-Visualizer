#include "widgets/fat/fat_tab.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QSplitter>
#include <QStackedWidget>

#include "logic/fat_handler.h"
#include "widgets/common/cluster_hex_dialog.h"
#include "widgets/fat/fat_chain_panel.h"
#include "widgets/fat/fat_entries_panel.h"

FATTab::FATTab(std::shared_ptr<logic::FATHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* layout = new QHBoxLayout(this);
    stack_ = new QStackedWidget(this);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    entries_panel_ = new FATEntriesPanel(logic_, splitter);
    chain_panel_ = new FATChainPanel(splitter);
    splitter->setSizes({500, 500});
    main_view_ = splitter;

    connect(entries_panel_, &FATEntriesPanel::entrySelected, this,
            [this](const logic::FATEntrySummary& e) {
        const logic::FATEntryLayout layout = logic_->get_fat_entry_layout(e.number);
        chain_panel_->showLayout(layout);
        entries_panel_->highlightChain(layout.chain.runs);
    });
    connect(entries_panel_, &FATEntriesPanel::selectionCleared, chain_panel_,
    &FATChainPanel::clearDetails);
    connect(chain_panel_, &FATChainPanel::clusterRequested, entries_panel_,
            [this](uint32_t cluster) { entries_panel_->goToEntry(cluster, false); });
    connect(chain_panel_, &FATChainPanel::rawRequested, this,
            [this](uint32_t cluster) { showClusterHexDialog(this, *logic_, cluster); });
    chain_panel_->setHexDigits(static_cast<int>(logic_->entry_bits() / 4));
    chain_panel_->setOtherFat(logic_->fat_copies().other);

    stack_->addWidget(main_view_);
    layout->addWidget(stack_);

    entries_panel_->loadInitialData();
}