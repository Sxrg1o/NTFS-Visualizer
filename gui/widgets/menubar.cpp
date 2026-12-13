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

    // View (filled by setViewTabs)
    menu_view_ = menubar->addMenu(tr("View"));
    setViewTabs({});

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

void MenuBar::setViewTabs(const QStringList& titles) {
    menu_view_->clear();
    if (titles.isEmpty()) {
        menu_view_->addAction(tr("No image open"))->setEnabled(false);
        return;
    }
    for (int i = 0; i < titles.size(); i++) {
        QAction* action = menu_view_->addAction(titles[i]);
        if (i < 9) action->setShortcut(QKeySequence(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_1 + i)));
        connect(action, &QAction::triggered, this, [this, i] { emit tabRequested(i); });
    }
}

void MenuBar::setTheme(const QString& theme) {
    theme_dark_->setEnabled(theme != "dark");
    theme_light_->setEnabled(theme != "light");
}
