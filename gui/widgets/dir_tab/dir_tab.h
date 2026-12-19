#pragma once

#include <QWidget>

#include <memory>

namespace logic { class FATHandler; }
class DirEntryPanel;
class DirTreePanel;

class DirTab : public QWidget {
    Q_OBJECT
public:
    explicit DirTab(std::shared_ptr<logic::FATHandler> handler, QWidget* parent = nullptr);

private:
    std::shared_ptr<logic::FATHandler> logic_;
    DirTreePanel* tree_panel_;
    DirEntryPanel* entry_panel_;
};
