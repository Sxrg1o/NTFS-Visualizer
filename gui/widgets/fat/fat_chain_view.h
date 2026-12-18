#pragma once

#include <QWidget>

#include <optional>
#include <vector>

#include "logic/fat_models.h"

// Draws a cluster chain as boxes
class FATChainView : public QWidget {
    Q_OBJECT
public:
    explicit FATChainView(QWidget* parent = nullptr);

    void setChain(const logic::FATChainInfo& chain);
    void clear();

    QSize sizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;

signals:
    void clusterClicked(uint32_t cluster);
    void clusterActivated(uint32_t cluster);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    enum class Kind { Cluster, Hidden, Arrow, More, End };
    struct Item {
        Kind kind = Kind::Cluster;
        QRect rect;
        uint32_t cluster = 0;   // Hidden: the first one hidden
        uint32_t count = 0;     // Hidden: how many are hidden
        size_t run = 0;
        bool run_start = false;
        bool run_end = false;
    };

    std::vector<Item> buildItems(int width, int* height, int* min_width = nullptr) const;
    void relayout();
    int itemAt(const QPoint& pos) const;
    QString endLabel() const;
    QString tooltipFor(const Item& item) const;

    std::optional<logic::FATChainInfo> chain_;
    std::vector<Item> items_;
    int box_width_ = 48;
    int min_width_ = 0;
    int hovered_ = -1;
    uint32_t current_ = 0;
};
