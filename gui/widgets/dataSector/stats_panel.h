#pragma once

#include <QHash>
#include <QWidget>

#include "logic/models.h"

class QLabel;

class StatisticsPanel : public QWidget {
    Q_OBJECT
public:
    explicit StatisticsPanel(QWidget* parent = nullptr);
    void updateStats(const logic::DataAreaInfo& info, const logic::ClusterChunk* page = nullptr);

private:
    QHash<QString, QLabel*> labels_;
};
