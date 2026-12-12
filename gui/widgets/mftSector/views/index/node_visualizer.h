#pragma once

#include <QWidget>

namespace logic { struct IndexTreeDisplayNode; }

// Draws the selected node and its children around a vertical spine
class NodeVisualizerWidget : public QWidget {
    Q_OBJECT
public:
    explicit NodeVisualizerWidget(QWidget* parent = nullptr);
    void setNodeData(const logic::IndexTreeDisplayNode* node);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QSize calculateRequiredSize() const;
    QString label(const logic::IndexTreeDisplayNode* node) const;

    const logic::IndexTreeDisplayNode* node_ = nullptr;
    QSize cached_size_{200, 120};
};
