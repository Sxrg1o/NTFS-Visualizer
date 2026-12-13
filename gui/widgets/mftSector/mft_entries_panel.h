#pragma once

#include <QWidget>

#include <memory>
#include <vector>

#include "logic/ntfs_models.h"

namespace logic { class NtfsHandler; }
class PaginationControls;
class QTableWidget;

class MFTEntriesPanel : public QWidget {
    Q_OBJECT
public:
    static constexpr int ENTRIES_PER_PAGE = 25;

    explicit MFTEntriesPanel(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent = nullptr);
    void loadInitialData();
    // Shows the page that starts at the first allocated entry >= `entry_number`
    void goToEntry(uint64_t entry_number);

signals:
    void entrySelected(const logic::MFTEntrySummary& entry);
    void selectionCleared();

private slots:
    void onEntrySelected();

private:
    bool loadPage(uint64_t start_entry);
    void updateTable();
    void updatePagination();

    std::shared_ptr<logic::NtfsHandler> logic_;
    std::vector<logic::MFTEntrySummary> entries_;
    std::vector<uint64_t> history_;     // Start entry of the previous pages
    uint64_t current_start_ = 0;
    uint64_t next_start_ = 0;
    uint64_t entry_count_ = 0;

    PaginationControls* pagination_;
    QTableWidget* table_;
};
