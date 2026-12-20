#pragma once

#include <QWidget>

#include <memory>

#include "logic/ntfs_models.h"

class IndexTreeModel;
class NodeVisualizerWidget;
class QFormLayout;
class QLabel;
class QPushButton;
class QTreeView;

class IndexTreeView : public QWidget {
    Q_OBJECT
public:
    explicit IndexTreeView(QWidget* parent = nullptr);
    void loadData(const logic::MFTEntrySummary& entry, std::shared_ptr<logic::IndexTreeDisplayNode> root);

signals:
    void backRequested();
    void entryRequested(uint64_t entry_number);
    void securityEntryRequested(uint32_t security_id);

private slots:
    void onNodeSelected(const QModelIndex& current);

private:
    QTreeView* tree_view_;
    IndexTreeModel* model_ = nullptr;
    QLabel* title_;
    QLabel* help_label_;
    QLabel* general_info_label_;
    QFormLayout* general_info_layout_;
    NodeVisualizerWidget* node_visualizer_;
    QPushButton* open_entry_btn_;
    QPushButton* open_sds_btn_;
    uint64_t selected_reference_ = 0;
    uint32_t selected_security_id_ = 0;
};
