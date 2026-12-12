#pragma once

#include <QWidget>

#include <cstdint>
#include <vector>

#include "fs_analyzer/ntfs/ntfs_structures.h"

class ClusterMapView : public QWidget {
    Q_OBJECT
public:
    static constexpr int SQUARE_SIZE = 16;
    static constexpr int SQUARE_SPACING = 6;
    static constexpr int NUM_COLS = 32;
    static QColor statusColor(ClusterStatus::Type status);

    explicit ClusterMapView(QWidget* parent = nullptr);
    void displayChunk(uint64_t start_cluster, std::vector<ClusterStatus::Type> statuses);
    QSize sizeHint() const override;

signals:
    void clusterClicked(uint64_t cluster);
    void clusterHovered(uint64_t cluster);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    int64_t clusterAt(const QPoint& pos) const;

    uint64_t start_cluster_ = 0;
    std::vector<ClusterStatus::Type> statuses_;
};
