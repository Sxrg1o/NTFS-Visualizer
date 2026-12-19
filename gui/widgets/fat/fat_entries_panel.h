#pragma once

#include <QWidget>
#include <QBrush>

#include <memory>
#include <vector>

#include "logic/fat_models.h"

namespace logic { class FATHandler; }
class PaginationControls;
class QLabel;
class QPushButton;
class QTableWidget;

class FATEntriesPanel : public QWidget {
    Q_OBJECT
public:
    static constexpr int ENTRIES_PER_PAGE = 25;

    explicit FATEntriesPanel(std::shared_ptr<logic::FATHandler> handler, QWidget* parent = nullptr);
    void loadInitialData();
    void goToEntry(uint32_t entry_number, bool select = true);
    void highlightChain(const std::vector<logic::ClusterRun>& runs);

signals:
    void entrySelected(const logic::FATEntrySummary& entry);
    void selectionCleared();

private slots:
    void onEntrySelected();
    void goToNextDiff();

private:
    bool loadPage(uint32_t start_entry);
    void updateTable();
    void updatePagination();
    void applyHighlight();

    std::shared_ptr<logic::FATHandler> logic_;
    std::vector<logic::FATEntrySummary> entries_;
    std::vector<logic::ClusterRun> chain_runs_;
    uint32_t current_start_ = 2;
    uint32_t entry_count_ = 0;

    QLabel* copies_;            // "2 FATs · mirrored · identical"
    QPushButton* next_diff_;
    PaginationControls* pagination_;
    QTableWidget* table_;
    QBrush chain_color_;
    int hex_digits_ = 8;
};
