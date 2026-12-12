#include "main_window.h"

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

#include "logic/ntfs_handler.h"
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
        tr("Device path of an NTFS partition (read-only access; may require administrator rights):"),
        QLineEdit::Normal, example, &ok);
    if (ok && !device.trimmed().isEmpty()) startImageLoad(device.trimmed(), true);
}

void MainWindow::startImageLoad(const QString& path, bool is_partition) {
    if (load_watcher_.isRunning()) return;

    // Views hold the old handler: destroy them before opening the new image
    tabs_screen_->clearViews();
    handler_.reset();

    current_path_ = path;
    current_is_partition_ = is_partition;
    menu_bar_->setRefreshEnabled(false);
    menu_bar_->setViewActionsEnabled(false);
    loading_screen_->setTitle(tr("Processing %1...").arg(QFileInfo(path).fileName()));
    stack_->setCurrentWidget(loading_screen_);

    const std::string std_path = path.toStdString();
    load_watcher_.setFuture(QtConcurrent::run([std_path, is_partition]() {
        LoadResult result;
        std::string error;
        auto handler = logic::NtfsHandler::open(std_path, is_partition, &error);
        if (handler) result.handler = std::move(handler);
        else result.error = QString::fromStdString(error);
        return result;
    }));
}

void MainWindow::refreshImage() {
    if (!current_path_.isEmpty()) startImageLoad(current_path_, current_is_partition_);
}

void MainWindow::onLoadFinished() {
    LoadResult result = load_watcher_.result();
    if (!result.handler) {
        QMessageBox::critical(this, tr("Loading Error"),
                              tr("Could not load or verify the image.\nError: %1").arg(result.error));
        current_path_.clear();
        setWindowTitle(tr("NTFS Visualizer"));
        stack_->setCurrentWidget(welcome_screen_);
        return;
    }

    handler_ = result.handler;
    tabs_screen_->setupViews(handler_);
    menu_bar_->setRefreshEnabled(true);
    menu_bar_->setViewActionsEnabled(true);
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

    if (theme == "dark") {
        QFile css(":/assets/styles.css");
        if (css.open(QIODevice::ReadOnly | QIODevice::Text)) {
            qApp->setStyleSheet(QString::fromUtf8(css.readAll()));
        } else {
            qWarning("Error finding the stylesheet resource");
        }
    } else {
        // Light theme: native Fusion look with the default palette
        qApp->setStyleSheet(QString());
    }
    qApp->setPalette(qApp->style()->standardPalette());
}

void MainWindow::showAbout() {
    QMessageBox::about(this, tr("About NTFS Visualizer"),
        tr("<h3>NTFS Visualizer</h3>"
           "<p>Read-only, educational viewer of the internal structures of NTFS: "
           "boot sector, Master File Table, attributes, B-tree indexes and cluster allocation.</p>"
           "<p>Parser written in C++17, interface in Qt %1.</p>").arg(QT_VERSION_STR));
}
