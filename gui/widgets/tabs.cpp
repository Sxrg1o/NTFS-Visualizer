#include "widgets/tabs.h"

#include <QTabWidget>
#include <QVBoxLayout>
#include <memory>

#include "fs_analyzer/core/context.h"

#include "widgets/boot_sector/boot_sector.h"
#include "widgets/data_sector/data_area.h"
#include "widgets/mft_sector/mft_tab.h"

#include "widgets/dir_tab/dir_tab.h"
#include "widgets/fat/fat_tab.h"

#include "logic/fat_handler.h"
#include "logic/ntfs_handler.h"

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
    data_area_view_ = nullptr;
    data_area_loaded_ = false;
}

void Tabs::setupViews(std::shared_ptr<logic::FsHandler> handler) {
    clearViews();
    QSignalBlocker blocker(tab_widget_);

    boot_sector_view_ = new BootSectorTab(handler);
    tab_widget_->addTab(boot_sector_view_, tr("Boot Sector"));

    addFileSystemTabs(handler);

    data_area_view_ = new DataAreaTab(handler);
    tab_widget_->addTab(data_area_view_, tr("Data Area"));

    tab_widget_->setCurrentIndex(0);
}

// Tabs of a single file system, shown between Boot Sector and Data Area. They
// get the handler of their file system, with the methods of their views.
void Tabs::addFileSystemTabs(const std::shared_ptr<logic::FsHandler>& handler) {
    switch (handler->type()) {
    case FSType::FS_NTFS: {
        auto ntfs = std::static_pointer_cast<logic::NtfsHandler>(handler);
        tab_widget_->addTab(new MFTTab(ntfs), tr("MFT"));
        break;
    }
    case FSType::FS_FAT: {
        auto fat = std::static_pointer_cast<logic::FATHandler>(handler);
        tab_widget_->addTab(new FATTab(fat), tr("FAT"));
        tab_widget_->addTab(new DirTab(fat), tr("Directories"));
        break;
    }
    case FSType::FS_UNKNOWN:
        break;
    }
}

QStringList Tabs::tabTitles() const {
    QStringList titles;
    for (int i = 0; i < tab_widget_->count(); i++) titles.append(tab_widget_->tabText(i));
    return titles;
}

void Tabs::setCurrentTab(int index) {
    if (index >= 0 && index < tab_widget_->count()) tab_widget_->setCurrentIndex(index);
}

void Tabs::onTabChanged(int index) {
    // The data area reads the whole allocation map: load it only when the tab is first shown
    if (tab_widget_->widget(index) == data_area_view_ && data_area_view_ && !data_area_loaded_) {
        data_area_view_->loadInitialData();
        data_area_loaded_ = true;
    }
}
