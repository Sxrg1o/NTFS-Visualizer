#pragma once

#include <QWidget>

#include "logic/fat_models.h"

class FATChainView;
class QFrame;
class QLabel;
class QPushButton;
class QScrollArea;

// Card with the entry and the chain that continues from it
class FATChainPanel : public QWidget {
    Q_OBJECT
public:
    explicit FATChainPanel(QWidget* parent = nullptr);
    void setHexDigits(int digits) { hex_digits_ = digits; }
    void setOtherFat(uint32_t index) { other_fat_ = index; }

public slots:
    void showLayout(const logic::FATEntryLayout& layout);
    void clearDetails();

signals:
    void clusterRequested(uint32_t cluster);
    void rawRequested(uint32_t cluster);

private:
    void applyEndColor();

    QLabel* message_;       // nothing selected
    QFrame* card_;
    QLabel* title_;
    QLabel* entry_;         // "FAT entry 0x00F · Next → 15"
    QLabel* other_;         // "In FAT 1: 0x0FFFFFFF · End of chain"
    QPushButton* raw_button_;
    QLabel* stats_;         // "20 clusters in 6 runs"
    QLabel* end_;           // "End of chain", or why it is broken
    QScrollArea* scroll_;
    FATChainView* view_;
    QLabel* hint_;

    uint32_t cluster_ = 0;
    bool broken_ = false;
    int hex_digits_ = 8;
    uint32_t other_fat_ = 1;
};
