#include "widgets/tabs.h"

#include <QTabWidget>
#include <QVBoxLayout>

#include "widgets/bootSector/boot_sector.h"
#include "widgets/dataSector/data_area.h"
#include "widgets/mftSector/mft_tab.h"

Tabs::Tabs(QWidget* parent) : QWidget(parent) {
    tab_widget_ = new QTabWidget(this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(tab_widget_);
    connect(tab_widget_, &QTabWidget::currentChanged, this, &Tabs::onTabChanged);
}

void Tabs::clearViews() {
    // QTabWidget::clear() only removes the pages: delete them too, otherwise
    // the old views (and their connections) would stay alive after a refresh
    QSignalBlocker blocker(tab_widget_);
    while (tab_widget_->count() > 0) {
        QWidget* page = tab_widget_->widget(0);
        tab_widget_->removeTab(0);
        page->deleteLater();
    }
    boot_sector_view_ = nullptr;
    mft_view_ = nullptr;
    data_area_view_ = nullptr;
    data_area_loaded_ = false;
}

void Tabs::setupViews(std::shared_ptr<logic::NtfsHandler> handler) {
    clearViews();
    QSignalBlocker blocker(tab_widget_);

    boot_sector_view_ = new BootSectorTab(handler);
    tab_widget_->addTab(boot_sector_view_, tr("Boot Sector"));

    mft_view_ = new MFTTab(handler);
    tab_widget_->addTab(mft_view_, tr("MFT"));

    data_area_view_ = new DataAreaTab(handler);
    tab_widget_->addTab(data_area_view_, tr("Data Area"));

    tab_widget_->setCurrentIndex(0);
}

void Tabs::setCurrentTab(int index) {
    if (index >= 0 && index < tab_widget_->count()) tab_widget_->setCurrentIndex(index);
}

void Tabs::onTabChanged(int index) {
    // The data area reads $Bitmap: load it only when the tab is first shown
    if (tab_widget_->widget(index) == data_area_view_ && data_area_view_ && !data_area_loaded_) {
        data_area_view_->loadInitialData();
        data_area_loaded_ = true;
    }
}
