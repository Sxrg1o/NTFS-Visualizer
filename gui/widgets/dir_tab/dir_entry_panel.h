#pragma once

#include <QWidget>

#include "logic/fat_models.h"

class FATChainView;
class HexView;
class QButtonGroup;
class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QTableWidget;

// Detail of a directory entry
class DirEntryPanel : public QWidget {
    Q_OBJECT
public:
    explicit DirEntryPanel(QWidget* parent = nullptr);

public slots:
    void showLayout(const logic::DirEntryLayout& layout);
    void clearDetails();

signals:
    void rawRequested(uint32_t cluster);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void showSlot(int slot);
    void onFieldSelected();
    void applyEndColor();

private:
    QTableWidget* createFieldsTable();
    void setDetailsVisible(bool visible);
    void updateSlotButtons();
    const logic::DirSlot& currentSlot() const;
    void fitScrollHeights();

    logic::DirEntryLayout layout_;
    int slot_ = -1;         // Index in layout_.disk_slots

    QLabel* message_;       // nothing selected
    QFrame* card_;
    QLabel* title_;
    QPushButton* raw_button_;
    QLabel* kind_;          // "FRAGME~1.BIN  ·  File"
    QLabel* stats_;         // "20,380 bytes  ·  20 clusters in 6 runs"
    QLabel* end_;           // "End of chain", or why there is none
    QScrollArea* chain_scroll_;
    FATChainView* chain_view_;
    QScrollArea* slots_scroll_;
    QWidget* slots_row_;
    QHBoxLayout* slots_layout_;
    QButtonGroup* slots_group_;
    QTableWidget* fields_table_;
    HexView* hex_view_;
};
