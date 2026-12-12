#pragma once

#include <QWidget>

#include <memory>

namespace logic { class NtfsHandler; }
class QTabWidget;
class BootSectorTab;
class DataAreaTab;
class MFTTab;

class Tabs : public QWidget {
    Q_OBJECT
public:
    explicit Tabs(QWidget* parent = nullptr);
    // Rebuilds every view for a newly opened image (old views are destroyed)
    void setupViews(std::shared_ptr<logic::NtfsHandler> handler);
    void clearViews();
    void setCurrentTab(int index);

private slots:
    void onTabChanged(int index);

private:
    QTabWidget* tab_widget_;
    BootSectorTab* boot_sector_view_ = nullptr;
    MFTTab* mft_view_ = nullptr;
    DataAreaTab* data_area_view_ = nullptr;
    bool data_area_loaded_ = false;
};
