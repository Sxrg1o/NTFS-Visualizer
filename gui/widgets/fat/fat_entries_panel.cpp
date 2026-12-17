#include "widgets/fat/fat_entries_panel.h"

#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "logic/fat_handler.h"
#include "utils/format.h"
#include "widgets/common/flag_color_delegate.h"
#include "widgets/common/pagination.h"

FATEntriesPanel::FATEntriesPanel(std::shared_ptr<logic::FATHandler> handler, QWidget* parent)
      : QWidget(parent), logic_(std::move(handler)) {

}

void FATEntriesPanel::loadInitialData() {

}

void FATEntriesPanel::goToEntry(uint32_t entry_number) {

}

void FATEntriesPanel::updateTable() {

}

void FATEntriesPanel::updatePagination() {

}

void FATEntriesPanel::highlightChain(const std::vector<logic::ClusterRun>& runs) {
    chain_runs_ = runs;
    applyHighlight();
}

void FATEntriesPanel::applyHighlight() {
    for (int row = 0; row < table_->rowCount(); ++row) {
        const uint64_t n = entries_[row].number;
        const bool in_chain = std::any_of(chain_runs_.begin(), chain_runs_.end(),
            [n](const logic::ClusterRun& r) { return r.first <= n && n <= r.last; });
        for (int col = 0; col < table_->columnCount(); ++col)
            table_->item(row, col)->setBackground(in_chain ? chain_color_ : QBrush());
    }
}

void FATEntriesPanel::onEntrySelected() {
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        emit selectionCleared();
        return;
    }
    const int row = rows.first().row();
    if (row >= 0 && row < static_cast<int>(entries_.size())) emit entrySelected(entries_[static_cast<size_t>(row)]);
}