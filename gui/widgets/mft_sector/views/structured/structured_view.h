#pragma once

#include <QWidget>

#include "logic/ntfs_models.h"

class MFTBlockVisualizer;
class MFTDetailInspector;
class QLabel;

class SplitMFTView : public QWidget {
    Q_OBJECT
public:
    explicit SplitMFTView(QWidget* parent = nullptr);
    void loadData(const logic::MFTEntrySummary& entry, const logic::MFTEntryLayout& layout);

signals:
    void backRequested();
    void entryRequested(uint64_t entry_number);

private:
    QLabel* title_;
    MFTBlockVisualizer* visualizer_;
    MFTDetailInspector* inspector_;
};
