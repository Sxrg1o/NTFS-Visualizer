#include "main_window.h"

#include "theme/theme.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QInputDialog>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleFactory>
#include <QtConcurrent/QtConcurrentRun>

#include <functional>
#include <memory>

#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/core/read.h"
#include "logic/fs_handler.h"
#include "platform/device_access.h"
#include "widgets/common/loading_screen.h"
#include "widgets/menubar.h"
#include "widgets/tabs.h"
#include "widgets/welcome.h"

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(tr("NTFS Visualizer"));
    resize(1200, 900);
    setMinimumSize(1000, 720);

    stack_ = new QStackedWidget(this);
    setCentralWidget(stack_);

    welcome_screen_ = new WelcomeScreen(this);
    tabs_screen_ = new Tabs(this);
    loading_screen_ = new LoadingScreen(this);
    stack_->addWidget(welcome_screen_);
    stack_->addWidget(tabs_screen_);
    stack_->addWidget(loading_screen_);

    menu_bar_ = new MenuBar(this);
    connect(menu_bar_, &MenuBar::openFileRequested, this, &MainWindow::openFile);
    connect(menu_bar_, &MenuBar::openPartitionRequested, this, &MainWindow::openPartition);
    connect(menu_bar_, &MenuBar::refreshRequested, this, &MainWindow::refreshImage);
    connect(menu_bar_, &MenuBar::exitRequested, this, &QWidget::close);
    connect(menu_bar_, &MenuBar::themeRequested, this, &MainWindow::loadTheme);
    connect(menu_bar_, &MenuBar::tabRequested, tabs_screen_, &Tabs::setCurrentTab);
    connect(menu_bar_, &MenuBar::aboutRequested, this, &MainWindow::showAbout);

    connect(welcome_screen_, &WelcomeScreen::imageSelected, this, [this](const QString& path) { startImageLoad(path); });
    connect(&load_watcher_, &QFutureWatcher<LoadResult>::finished, this, &MainWindow::onLoadFinished);

    loadTheme("dark");
}

MainWindow::~MainWindow() {
    load_watcher_.waitForFinished();
}

void MainWindow::openFile() {
    welcome_screen_->openFileDialog();
}

void MainWindow::openPartition() {
#ifdef _WIN32
    const QString example = "\\\\.\\D:";
#else
    const QString example = "/dev/sdb1";
#endif
    bool ok = false;
    const QString device = QInputDialog::getText(this, tr("Open Partition"),
        tr("Device path of an NTFS or FAT partition (read-only access; may require administrator rights):"),
        QLineEdit::Normal, example, &ok);
    if (ok && !device.trimmed().isEmpty()) startImageLoad(device.trimmed(), true);
}

namespace {

// Runs on a worker thread. Opens `path`; when it is a partition the user may not
// read, asks the system for access (password dialog / UAC prompt) instead of
// failing. `grant` comes in with the previous authorization for this path (File >
// Refresh) and goes out with the one in use, if any.
LoadResult open_source(const std::string& path, bool is_partition, void* window,
                       std::shared_ptr<platform::DeviceGrant> grant, const std::function<void()>& on_prompt) {
    LoadResult result;
    std::string error;
    auto open_with = [&](const std::shared_ptr<platform::DeviceGrant>& from) {
        auto reader = std::make_unique<FileReader>();
        if (!reader->adopt(from->duplicate(), from->raw_device())) {
            error = describe_open_error(path, is_partition, *reader);
            return;
        }
        result.handler = logic::open_handler(std::move(reader), path, is_partition, &error);
        if (result.handler) result.grant = from;
    };

    if (grant && grant->path() == path) {
        open_with(grant);
    } else {
        auto reader = std::make_unique<FileReader>();
        if (reader->open(path)) {
            result.handler = logic::open_handler(std::move(reader), path, is_partition, &error);
        } else {
            error = describe_open_error(path, is_partition, *reader);
            const bool device = is_partition || is_device_path(path);
            if (device && reader->open_error() == OpenError::PermissionDenied) {
                on_prompt();
                const platform::GrantResult asked = platform::request_device_access(path, window);
                switch (asked.status) {
                case platform::GrantStatus::Granted:
                    open_with(asked.grant);
                    break;
                case platform::GrantStatus::Cancelled:
                    error = "Access to the partition was not granted.\n\n" + error;
                    break;
                default:
                    if (!asked.message.empty()) error += "\n\n(Could not ask the system for access: " + asked.message + ")";
                    break;
                }
            }
        }
    }
    if (!result.handler) result.error = QString::fromStdString(error);
    return result;
}

} // namespace

void MainWindow::startImageLoad(const QString& path, bool is_partition) {
    if (load_watcher_.isRunning()) return;

    // Views hold the old handler: destroy them before opening the new image
    tabs_screen_->clearViews();
    handler_.reset();

    current_path_ = path;
    current_is_partition_ = is_partition;
    menu_bar_->setRefreshEnabled(false);
    menu_bar_->setViewTabs({});
    loading_screen_->setTitle(tr("Processing %1...").arg(QFileInfo(path).fileName()));
    stack_->setCurrentWidget(loading_screen_);

    const std::string std_path = path.toStdString();
    void* window = reinterpret_cast<void*>(winId());   // Parent of the UAC prompt (Windows)
    auto grant = device_grant_;
    device_grant_.reset();
    const QString name = QFileInfo(path).fileName();
    auto on_prompt = [this, name]() {
        QMetaObject::invokeMethod(this, [this, name]() {
            loading_screen_->setTitle(tr("Waiting for permission to read %1...").arg(name));
        }, Qt::QueuedConnection);
    };
    load_watcher_.setFuture(QtConcurrent::run([std_path, is_partition, window, grant, on_prompt]() {
        return open_source(std_path, is_partition, window, grant, on_prompt);
    }));
}

void MainWindow::refreshImage() {
    if (!current_path_.isEmpty()) startImageLoad(current_path_, current_is_partition_);
}

void MainWindow::onLoadFinished() {
    LoadResult result = load_watcher_.result();
    if (!result.handler) {
        // Plain, selectable text: the message may include commands to copy
        QMessageBox box(QMessageBox::Critical, tr("Could not open"), result.error, QMessageBox::Ok, this);
        box.setTextFormat(Qt::PlainText);
        box.setTextInteractionFlags(Qt::TextSelectableByMouse);
        box.exec();
        current_path_.clear();
        setWindowTitle(tr("NTFS Visualizer"));
        stack_->setCurrentWidget(welcome_screen_);
        return;
    }

    handler_ = result.handler;
    device_grant_ = result.grant;
    tabs_screen_->setupViews(handler_);
    menu_bar_->setRefreshEnabled(true);
    menu_bar_->setViewTabs(tabs_screen_->tabTitles());
    setWindowTitle(tr("NTFS Visualizer - %1").arg(QFileInfo(current_path_).fileName()));
    transitionTo(tabs_screen_);
}

void MainWindow::transitionTo(QWidget* target) {
    // windowOpacity only works on top-level windows: fade child widgets with an effect
    auto* effect = new QGraphicsOpacityEffect(target);
    target->setGraphicsEffect(effect);
    stack_->setCurrentWidget(target);

    auto* animation = new QPropertyAnimation(effect, "opacity", target);
    animation->setDuration(300);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setEasingCurve(QEasingCurve::InOutQuad);
    connect(animation, &QPropertyAnimation::finished, target, [target] { target->setGraphicsEffect(nullptr); });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::loadTheme(const QString& theme) {
    current_theme_ = theme;
    menu_bar_->setTheme(theme);
    Theme::instance().apply(theme == "light" ? Theme::Mode::Light : Theme::Mode::Dark);
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About NTFS Visualizer"),
        tr("<h3>NTFS Visualizer %2</h3>"
           "<p>Read-only, educational viewer of the internal structures of file systems.</p>"
           "<p><b>NTFS</b>: boot sector, Master File Table, attributes, B-tree indexes and cluster allocation.<br>"
           "<b>FAT12, FAT16 and FAT32</b>: boot sector, File Allocation Table, cluster chains, directories "
           "and cluster allocation.</p>"
           "<p>Parser written in C++17, interface in Qt %1.</p>").arg(QStringLiteral(QT_VERSION_STR), QApplication::applicationVersion()));
}
