#include "widgets/fat/fat_entries_panel.h"

#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "logic/fat_handler.h"
#include "theme/theme.h"
#include "utils/format.h"
#include "widgets/common/pagination.h"
#include "widgets/fat/fat_entry_text.h"

namespace {

constexpr uint32_t FIRST_ENTRY = 2;

class RowBackgroundDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const QVariant background = index.data(Qt::BackgroundRole);
        if (background.canConvert<QBrush>() && !(option.state & QStyle::State_Selected))
            painter->fillRect(option.rect, background.value<QBrush>());
        QStyledItemDelegate::paint(painter, option, index);
    }
};

} // namespace

FATEntriesPanel::FATEntriesPanel(std::shared_ptr<logic::FATHandler> handler, QWidget* parent)
      : QWidget(parent), logic_(std::move(handler)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* header = new QLabel(tr("FAT ENTRIES"), this);
    header->setObjectName("panelHeader");

    pagination_ = new PaginationControls(false, this);
    pagination_->setInputPlaceholder(tr("Entry #"));
    pagination_->setToolTip(tr("Type an entry number and press Enter to jump to it"));

    table_ = new QTableWidget(this);
    table_->setColumnCount(3);
    table_->setHorizontalHeaderLabels({tr("Entry"), tr("Value"), tr("Type")});
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->verticalHeader()->setVisible(false);
    table_->setItemDelegate(new RowBackgroundDelegate(table_));
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    connect(table_, &QTableWidget::itemSelectionChanged, this, &FATEntriesPanel::onEntrySelected);

    layout->addWidget(header);
    layout->addWidget(pagination_);
    layout->addWidget(table_);

    connect(pagination_, &PaginationControls::firstClicked, this, [this] { loadPage(FIRST_ENTRY); });
    connect(pagination_, &PaginationControls::prevClicked, this, [this] {
        if (current_start_ >= FIRST_ENTRY + ENTRIES_PER_PAGE) loadPage(current_start_ - ENTRIES_PER_PAGE);
    });
    connect(pagination_, &PaginationControls::nextClicked, this, [this] {
        loadPage(current_start_ + ENTRIES_PER_PAGE);
    });
    connect(pagination_, &PaginationControls::inputSubmitted, this, [this](const QString& text) {
        bool ok = false;
        const qulonglong entry = text.trimmed().toULongLong(&ok);
        if (ok && entry <= UINT32_MAX) goToEntry(static_cast<uint32_t>(entry));
        else updatePagination();
    });

    connect(&Theme::instance(), &Theme::changed, this, &FATEntriesPanel::applyHighlight);
}

void FATEntriesPanel::loadInitialData() {
    entry_count_ = static_cast<uint32_t>(logic_->data_area_info().total_clusters);
    hex_digits_ = static_cast<int>(logic_->entry_bits() / 4);
    loadPage(FIRST_ENTRY);
}

void FATEntriesPanel::goToEntry(uint32_t entry_number, bool select) {
    if (entry_number < FIRST_ENTRY || entry_number >= FIRST_ENTRY + entry_count_) {
        updatePagination();
        return;
    }
    const uint32_t start = FIRST_ENTRY + (entry_number - FIRST_ENTRY) / ENTRIES_PER_PAGE * ENTRIES_PER_PAGE;
    if (!loadPage(start)) return;
    const int row = static_cast<int>(entry_number - start);
    if (select) table_->selectRow(row);
    else table_->scrollToItem(table_->item(row, 0));
}

bool FATEntriesPanel::loadPage(uint32_t start_entry) {
    auto entries = logic_->list_fat_entries(start_entry, ENTRIES_PER_PAGE);
    if (entries.empty()) {
        updatePagination();
        return false;
    }
    current_start_ = start_entry;
    entries_ = std::move(entries);
    updateTable();
    updatePagination();
    return true;
}

void FATEntriesPanel::updateTable() {
    QSignalBlocker blocker(table_);
    table_->clearSelection();
    table_->setRowCount(static_cast<int>(entries_.size()));
    for (int row = 0; row < static_cast<int>(entries_.size()); row++) {
        const auto& entry = entries_[static_cast<size_t>(row)];
        table_->setItem(row, 0, new QTableWidgetItem(QString::number(entry.number)));
        auto* raw_item = new QTableWidgetItem(fatRawText(entry.raw, hex_digits_));
        raw_item->setFont(Theme::monoFont(std::max(table_->font().pointSize(), 10)));
        table_->setItem(row, 1, raw_item);
        table_->setItem(row, 2, new QTableWidgetItem(fatEntryText(entry.type, entry.raw)));
    }
    applyHighlight();
}

void FATEntriesPanel::updatePagination() {
    const uint32_t end = FIRST_ENTRY + entry_count_;
    const bool has_prev = current_start_ > FIRST_ENTRY;
    const bool has_next = current_start_ + ENTRIES_PER_PAGE < end;
    pagination_->setButtonsEnabled(has_prev, has_prev, has_next, false);
    pagination_->setInputText(QString());
    if (entries_.empty()) {
        pagination_->setInfoText(tr("No entries"));
    } else {
        pagination_->setInfoText(tr("Entries %1 - %2 of %3")
            .arg(entries_.front().number).arg(entries_.back().number).arg(fmt::groupDigits(end - 1)));
    }
}

void FATEntriesPanel::highlightChain(const std::vector<logic::ClusterRun>& runs) {
    chain_runs_ = runs;
    applyHighlight();
}

void FATEntriesPanel::applyHighlight() {
    const Theme::Colors& theme = Theme::colors();
    chain_color_ = QBrush(Theme::mix(theme.surface, theme.accent, 0.25));
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto& entry = entries_[static_cast<size_t>(row)];
        const uint32_t n = entry.number;
        const bool in_chain = std::any_of(chain_runs_.begin(), chain_runs_.end(),
            [n](const logic::ClusterRun& r) { return r.first <= n && n <= r.last; });
        for (int col = 0; col < table_->columnCount(); ++col)
            table_->item(row, col)->setBackground(in_chain ? chain_color_ : QBrush());
        table_->item(row, 2)->setForeground(fatEntryColor(entry.type));
    }
}

void FATEntriesPanel::onEntrySelected() {
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        chain_runs_.clear();
        applyHighlight();
        emit selectionCleared();
        return;
    }
    const int row = rows.first().row();
    if (row >= 0 && row < static_cast<int>(entries_.size())) emit entrySelected(entries_[static_cast<size_t>(row)]);
}