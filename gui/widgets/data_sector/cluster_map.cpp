#include "widgets/data_sector/cluster_map.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include "theme/theme.h"
#include "utils/format.h"

namespace {
constexpr int kStep = ClusterMapView::SQUARE_SIZE + ClusterMapView::SQUARE_SPACING;
}

QColor ClusterMapView::statusColor(ClusterStatus::Type status) {
    switch (status) {
        case ClusterStatus::FREE: return Theme::colors().green;
        case ClusterStatus::USED: return Theme::colors().blue;
        case ClusterStatus::BAD: return Theme::colors().red;
    }
    return Theme::colors().text;
}

ClusterMapView::ClusterMapView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumHeight(kStep * 32);
}

void ClusterMapView::displayChunk(uint64_t start_cluster, std::vector<ClusterStatus::Type> statuses) {
    start_cluster_ = start_cluster;
    statuses_ = std::move(statuses);
    updateGeometry();
    update();
}

QSize ClusterMapView::sizeHint() const {
    const int rows = static_cast<int>((statuses_.size() + NUM_COLS - 1) / NUM_COLS);
    return QSize(kStep * NUM_COLS, std::max(rows, 32) * kStep);
}

void ClusterMapView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setPen(Qt::NoPen);
    for (size_t i = 0; i < statuses_.size(); i++) {
        const int row = static_cast<int>(i / NUM_COLS);
        const int col = static_cast<int>(i % NUM_COLS);
        painter.setBrush(statusColor(statuses_[i]));
        painter.drawRect(col * kStep, row * kStep, SQUARE_SIZE, SQUARE_SIZE);
    }
}

int64_t ClusterMapView::clusterAt(const QPoint& pos) const {
    if (pos.x() < 0 || pos.y() < 0) return -1;
    const int col = pos.x() / kStep;
    const int row = pos.y() / kStep;
    if (col >= NUM_COLS) return -1;
    // Ignore the gaps between squares
    if (pos.x() % kStep >= SQUARE_SIZE || pos.y() % kStep >= SQUARE_SIZE) return -1;
    const uint64_t local = static_cast<uint64_t>(row) * NUM_COLS + static_cast<uint64_t>(col);
    if (local >= statuses_.size()) return -1;
    return static_cast<int64_t>(start_cluster_ + local);
}

void ClusterMapView::mousePressEvent(QMouseEvent* event) {
    const int64_t cluster = clusterAt(event->pos());
    if (cluster >= 0) emit clusterClicked(static_cast<uint64_t>(cluster));
}

void ClusterMapView::mouseMoveEvent(QMouseEvent* event) {
    const int64_t cluster = clusterAt(event->pos());
    if (cluster >= 0) {
        emit clusterHovered(static_cast<uint64_t>(cluster));
        QToolTip::showText(event->globalPosition().toPoint(), tr("Cluster: %1").arg(fmt::groupDigits(static_cast<uint64_t>(cluster))), this);
    } else {
        QToolTip::hideText();
    }
}
