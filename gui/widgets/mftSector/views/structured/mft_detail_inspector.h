#pragma once

#include <QHash>
#include <QWidget>

#include "logic/ntfs_models.h"

class QScrollArea;
class QVBoxLayout;

class MFTDetailInspector : public QWidget {
    Q_OBJECT
public:
    explicit MFTDetailInspector(QWidget* parent = nullptr);
    void loadDetails(const logic::MFTEntryLayout& layout);

public slots:
    void highlightAndScrollToBlock(const QString& block_id);

signals:
    void entryRequested(uint64_t entry_number);

private:
    void clear();

    QScrollArea* scroll_area_;
    QVBoxLayout* content_layout_;
    QHash<QString, QWidget*> blocks_;
};
