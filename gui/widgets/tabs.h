#pragma once

#include <QStringList>
#include <QWidget>

#include <memory>

namespace logic { class FsHandler; }
class QTabWidget;
class BootSectorTab;
class DataAreaTab;

class Tabs : public QWidget {
    Q_OBJECT
public:
    explicit Tabs(QWidget* parent = nullptr);
    // Rebuilds every view for a newly opened image (old views are destroyed):
    // the views every file system has plus the ones of its file system
    void setupViews(std::shared_ptr<logic::FsHandler> handler);
    void clearViews();
    void setCurrentTab(int index);
    // Titles of the tabs shown, in order
    QStringList tabTitles() const;

private slots:
    void onTabChanged(int index);

private:
    void addFileSystemTabs(const std::shared_ptr<logic::FsHandler>& handler);

    QTabWidget* tab_widget_;
    BootSectorTab* boot_sector_view_ = nullptr;
    DataAreaTab* data_area_view_ = nullptr;
    bool data_area_loaded_ = false;
};
