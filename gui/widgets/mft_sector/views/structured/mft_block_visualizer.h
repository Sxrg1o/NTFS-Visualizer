#pragma once

#include <QWidget>

#include <optional>
#include <vector>

#include "logic/ntfs_models.h"

// Proportional drawing of an MFT record: header, attributes, end marker and free space
class MFTBlockVisualizer : public QWidget {
    Q_OBJECT
public:
    explicit MFTBlockVisualizer(QWidget* parent = nullptr);
    void loadLayout(const logic::MFTEntryLayout& layout);

signals:
    void blockHovered(const QString& block_id);
    void blockClicked(const QString& block_id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Block {
        QString id;
        QString label;
        QString tooltip;
        uint64_t offset;
        uint64_t size;
        QColor color;
        QColor border;
        bool dashed;
        QRect rect;
    };
    void layoutBlocks();
    QString blockAt(const QPoint& pos) const;

    std::optional<logic::MFTEntryLayout> layout_;
    std::vector<Block> blocks_;
    QString hovered_ = "none";
};
