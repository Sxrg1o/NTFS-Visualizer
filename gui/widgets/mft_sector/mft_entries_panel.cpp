#include "widgets/mft_sector/mft_entries_panel.h"

#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QVBoxLayout>

#include "logic/ntfs_handler.h"
#include "utils/format.h"
#include "widgets/common/flag_color_delegate.h"
#include "widgets/common/pagination.h"

MFTEntriesPanel::MFTEntriesPanel(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 0, 10, 0);
    layout->setSpacing(10);

    auto* header = new QLabel(tr("MFT ENTRIES"), this);
    header->setObjectName("panelHeader");

    pagination_ = new PaginationControls(false, this);
    pagination_->setInputPlaceholder(tr("Entry #"));
    pagination_->setToolTip(tr("Type an entry number and press Enter to jump to it"));

    table_ = new QTableWidget(this);
    table_->setColumnCount(3);
    table_->setHorizontalHeaderLabels({tr("Entry"), tr("Name"), tr("Type")});
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->setItemDelegateForColumn(2, new MultiColorFlagsDelegate(table_));
    connect(table_, &QTableWidget::itemSelectionChanged, this, &MFTEntriesPanel::onEntrySelected);

    layout->addWidget(header);
    layout->addWidget(pagination_);
    layout->addWidget(table_);

    connect(pagination_, &PaginationControls::firstClicked, this, [this] {
        history_.clear();
        loadPage(0);
    });
    connect(pagination_, &PaginationControls::prevClicked, this, [this] {
        if (history_.empty()) return;
        const uint64_t start = history_.back();
        history_.pop_back();
        loadPage(start);
    });
    connect(pagination_, &PaginationControls::nextClicked, this, [this] {
        history_.push_back(current_start_);
        if (!loadPage(next_start_)) history_.pop_back();
    });
    connect(pagination_, &PaginationControls::inputSubmitted, this, [this](const QString& text) {
        bool ok = false;
        const uint64_t entry = text.trimmed().toULongLong(&ok);
        if (ok) goToEntry(entry);
        else updatePagination();
    });
}

void MFTEntriesPanel::loadInitialData() {
    entry_count_ = logic_->mft_entry_count();
    history_.clear();
    loadPage(0);
}

void MFTEntriesPanel::goToEntry(uint64_t entry_number) {
    if (entry_number >= entry_count_) {
        updatePagination();
        return;
    }
    const uint64_t previous = current_start_;
    if (!loadPage(entry_number)) return;
    if (previous != entry_number) history_.push_back(previous);
    if (!entries_.empty() && entries_.front().entry_number == entry_number) table_->selectRow(0);
}

bool MFTEntriesPanel::loadPage(uint64_t start_entry) {
    auto [entries, slots_checked] = logic_->mft_entries_paginated(start_entry, ENTRIES_PER_PAGE);
    if (entries.empty() && start_entry > 0) {
        updatePagination();
        return false;
    }
    current_start_ = start_entry;
    next_start_ = start_entry + slots_checked;
    entries_ = std::move(entries);
    updateTable();
    updatePagination();
    return true;
}

void MFTEntriesPanel::updateTable() {
    QSignalBlocker blocker(table_);
    table_->clearSelection();
    table_->setRowCount(static_cast<int>(entries_.size()));
    for (int row = 0; row < static_cast<int>(entries_.size()); row++) {
        const auto& entry = entries_[static_cast<size_t>(row)];
        QString name = fmt::qs(entry.file_name);
        if (entry.is_extension) name += tr("  [extension of #%1]").arg(entry.base_entry);
        table_->setItem(row, 0, new QTableWidgetItem(QString::number(entry.entry_number)));
        table_->setItem(row, 1, new QTableWidgetItem(name));
        table_->setItem(row, 2, new QTableWidgetItem(fmt::qs(entry.permissions)));
    }
    blocker.unblock();
    emit selectionCleared();
}

void MFTEntriesPanel::updatePagination() {
    const bool has_prev = !history_.empty();
    const bool has_next = entries_.size() == static_cast<size_t>(ENTRIES_PER_PAGE) && next_start_ < entry_count_;
    pagination_->setButtonsEnabled(current_start_ > 0, has_prev, has_next, false);
    pagination_->setInputText(QString());
    if (entries_.empty()) {
        pagination_->setInfoText(tr("No allocated entries"));
    } else {
        pagination_->setInfoText(tr("Entries %1 - %2 of %3")
            .arg(entries_.front().entry_number).arg(entries_.back().entry_number).arg(fmt::groupDigits(entry_count_)));
    }
}

void MFTEntriesPanel::onEntrySelected() {
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        emit selectionCleared();
        return;
    }
    const int row = rows.first().row();
    if (row >= 0 && row < static_cast<int>(entries_.size())) emit entrySelected(entries_[static_cast<size_t>(row)]);
}
