#pragma once

#include <QObject>
#include <QStringList>

class QAction;
class QMainWindow;
class QMenu;
class QMenuBar;

class MenuBar : public QObject {
    Q_OBJECT
public:
    explicit MenuBar(QMainWindow* main_window);

    void setRefreshEnabled(bool enabled);
    // Fills View with one entry (Ctrl+1, Ctrl+2...) per tab; empty when no image is open
    void setViewTabs(const QStringList& titles);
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
    QMenu* menu_view_;
};
