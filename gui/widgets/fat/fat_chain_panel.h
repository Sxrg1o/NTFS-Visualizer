#pragma once

#include <QWidget>

#include "logic/fat_models.h"

class QLabel;
class QListWidget;

class FATChainPanel : public QWidget {
    Q_OBJECT
public:
    explicit FATChainPanel(QWidget* parent = nullptr);

public slots:
    void showLayout(const logic::FATEntryLayout& layout);
    void clearDetails();

    signals:
    void clusterRequested(uint32_t cluster);

private:
    QLabel* summary_;   // "14–16 → 20–22 → … → 44–48 (EOC)"
    QLabel* stats_;     // "18 clusters, 6 tramos"
    QListWidget* runs_; // un tramo por fila (clicable)
};