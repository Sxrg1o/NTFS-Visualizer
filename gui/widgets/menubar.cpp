#include "widgets/menubar.h"

#include <QAction>
#include <QKeySequence>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>

MenuBar::MenuBar(QMainWindow* main_window) : QObject(main_window) {
    QMenuBar* menubar = main_window->menuBar();
    menubar->setObjectName("menuBar");

    // File
    QMenu* menu_file = menubar->addMenu(tr("File"));
    QMenu* menu_open = menu_file->addMenu(tr("Open"));
    QAction* action_file = menu_open->addAction(tr("Image File..."));
    action_file->setShortcut(QKeySequence::Open);
    QAction* action_partition = menu_open->addAction(tr("Partition / Device..."));

    action_refresh_ = menu_file->addAction(tr("Refresh"));
    action_refresh_->setShortcut(QKeySequence(Qt::Key_F5));
    action_refresh_->setEnabled(false);
    menu_file->addSeparator();
    QAction* action_exit = menu_file->addAction(tr("Exit"));
    action_exit->setShortcut(QKeySequence::Quit);

    // View
    QMenu* menu_view = menubar->addMenu(tr("View"));
    const QStringList tabs = {tr("Boot Sector"), tr("MFT"), tr("Data Area")};
    for (int i = 0; i < tabs.size(); i++) {
        QAction* action = menu_view->addAction(tabs[i]);
        action->setShortcut(QKeySequence(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_1 + i)));
        action->setEnabled(false);
        connect(action, &QAction::triggered, this, [this, i] { emit tabRequested(i); });
        view_actions_.append(action);
    }

    // Options
    QMenu* menu_options = menubar->addMenu(tr("Options"));
    QMenu* menu_theme = menu_options->addMenu(tr("Theme"));
    theme_dark_ = menu_theme->addAction(tr("Dark Theme"));
    theme_light_ = menu_theme->addAction(tr("Light Theme"));

    // Help
    QMenu* menu_help = menubar->addMenu(tr("Help"));
    QAction* action_about = menu_help->addAction(tr("About NTFS Visualizer"));

    connect(action_file, &QAction::triggered, this, &MenuBar::openFileRequested);
    connect(action_partition, &QAction::triggered, this, &MenuBar::openPartitionRequested);
    connect(action_refresh_, &QAction::triggered, this, &MenuBar::refreshRequested);
    connect(action_exit, &QAction::triggered, this, &MenuBar::exitRequested);
    connect(theme_dark_, &QAction::triggered, this, [this] { emit themeRequested("dark"); });
    connect(theme_light_, &QAction::triggered, this, [this] { emit themeRequested("light"); });
    connect(action_about, &QAction::triggered, this, &MenuBar::aboutRequested);
}

void MenuBar::setRefreshEnabled(bool enabled) { action_refresh_->setEnabled(enabled); }

void MenuBar::setViewActionsEnabled(bool enabled) {
    for (QAction* action : view_actions_) action->setEnabled(enabled);
}

void MenuBar::setTheme(const QString& theme) {
    theme_dark_->setEnabled(theme != "dark");
    theme_light_->setEnabled(theme != "light");
}
