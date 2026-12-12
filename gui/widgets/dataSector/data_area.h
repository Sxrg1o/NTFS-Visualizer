#pragma once

#include <QWidget>

#include <memory>

#include "logic/models.h"

namespace logic { class NtfsHandler; }
class ClusterMapView;
class PaginationControls;
class QLabel;
class StatisticsPanel;

class DataAreaTab : public QWidget {
    Q_OBJECT
public:
    explicit DataAreaTab(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent = nullptr);
    void loadInitialData();

private slots:
    void goToPage(int64_t page);
    void showClusterDetail(uint64_t cluster);

private:
    QWidget* createLegend();

    std::shared_ptr<logic::NtfsHandler> logic_;
    logic::DataAreaInfo info_;
    int64_t current_page_ = 0;
    int64_t total_pages_ = 0;

    PaginationControls* pagination_;
    ClusterMapView* cluster_map_;
    StatisticsPanel* stats_panel_;
    QLabel* status_bar_;
};
