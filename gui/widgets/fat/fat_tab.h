#pragma once

#include <QWidget>

#include <memory>

namespace logic { class FATHandler; }
class FATEntriesPanel;
class FATChainPanel;
class QStackedWidget;

class FATTab : public QWidget {
    Q_OBJECT
public:
    explicit FATTab(std::shared_ptr<logic::FATHandler> handler, QWidget* parent = nullptr);

private:
    std::shared_ptr<logic::FATHandler> logic_;
    QStackedWidget* stack_;
    QWidget* main_view_;
    FATEntriesPanel* entries_panel_;
    FATChainPanel* chain_panel_;
};
