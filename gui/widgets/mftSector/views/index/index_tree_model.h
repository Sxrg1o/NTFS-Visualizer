#pragma once

#include <QAbstractItemModel>

#include <memory>

#include "logic/ntfs_models.h"

class IndexTreeModel : public QAbstractItemModel {
    Q_OBJECT
public:
    explicit IndexTreeModel(std::shared_ptr<logic::IndexTreeDisplayNode> root, QObject* parent = nullptr);

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    static const logic::IndexTreeDisplayNode* nodeFrom(const QModelIndex& index);

private:
    std::shared_ptr<logic::IndexTreeDisplayNode> root_;
};
