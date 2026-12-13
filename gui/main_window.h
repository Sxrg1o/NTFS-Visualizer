#pragma once

#include <QFutureWatcher>
#include <QMainWindow>

#include <memory>
#include <string>

namespace logic { class NtfsHandler; }
namespace platform { class DeviceGrant; }
class LoadingScreen;
class MenuBar;
class QStackedWidget;
class Tabs;
class WelcomeScreen;

struct LoadResult {
    std::shared_ptr<logic::NtfsHandler> handler;
    // Partition opened with the system's authorization (null for images)
    std::shared_ptr<platform::DeviceGrant> grant;
    QString error;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

public slots:
    void startImageLoad(const QString& path, bool is_partition = false);

private slots:
    void openFile();
    void openPartition();
    void refreshImage();
    void onLoadFinished();
    void loadTheme(const QString& theme);
    void showAbout();

private:
    void transitionTo(QWidget* target);

    QStackedWidget* stack_;
    WelcomeScreen* welcome_screen_;
    LoadingScreen* loading_screen_;
    Tabs* tabs_screen_;
    MenuBar* menu_bar_;

    std::shared_ptr<logic::NtfsHandler> handler_;
    QString current_path_;
    bool current_is_partition_ = false;
    // Kept while a partition opened with authorization is shown: Refresh reuses it
    std::shared_ptr<platform::DeviceGrant> device_grant_;
    QFutureWatcher<LoadResult> load_watcher_;
    QString current_theme_;
};
