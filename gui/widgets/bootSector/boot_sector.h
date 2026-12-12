#pragma once

#include <QWidget>

#include <memory>

#include "logic/models.h"

namespace logic { class NtfsHandler; }
class HexView;
class QPushButton;
class QStackedWidget;
class QTableWidget;

class BootSectorTab : public QWidget {
    Q_OBJECT
public:
    explicit BootSectorTab(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent = nullptr);

private slots:
    void onSelectionChanged();

private:
    void loadInitialData();
    QTableWidget* createStructuredTable();

    std::shared_ptr<logic::NtfsHandler> logic_;
    logic::BootSectorInfo info_;
    QStackedWidget* view_stack_;
    QTableWidget* structured_table_;
    HexView* hex_view_;
    QPushButton* button_raw_;
};
