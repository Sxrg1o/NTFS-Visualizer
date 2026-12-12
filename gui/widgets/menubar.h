#pragma once

#include <QObject>

class QAction;
class QMainWindow;
class QMenuBar;

class MenuBar : public QObject {
    Q_OBJECT
public:
    explicit MenuBar(QMainWindow* main_window);

    void setRefreshEnabled(bool enabled);
    void setViewActionsEnabled(bool enabled);
    void setTheme(const QString& theme);

signals:
    void openFileRequested();
    void openPartitionRequested();
    void refreshRequested();
    void exitRequested();
    void themeRequested(const QString& theme);
    void tabRequested(int index);
    void aboutRequested();

private:
    QAction* action_refresh_;
    QAction* theme_dark_;
    QAction* theme_light_;
    QList<QAction*> view_actions_;
};
