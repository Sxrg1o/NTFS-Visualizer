#pragma once

#include <QWidget>

#include <cstdint>
#include <memory>

namespace logic {
class FATHandler;
struct DirEntrySummary;
}
class QTreeWidget;
class QTreeWidgetItem;

// Tree of the volume
class DirTreePanel : public QWidget {
    Q_OBJECT
public:
    explicit DirTreePanel(std::shared_ptr<logic::FATHandler> handler, QWidget* parent = nullptr);
    void loadInitialData();

signals:
    void entrySelected(uint32_t dir_cluster, uint32_t index);
    void selectionCleared();

private slots:
    void onItemExpanded(QTreeWidgetItem* item);
    void onSelectionChanged();
    void applyThemeColors();

private:
    void loadDirectory(QTreeWidgetItem* parent, uint32_t cluster);
    QTreeWidgetItem* createItem(const logic::DirEntrySummary& entry, uint32_t dir_cluster) const;
    void colorItem(QTreeWidgetItem* item) const;

    std::shared_ptr<logic::FATHandler> logic_;
    QTreeWidget* tree_;
};
