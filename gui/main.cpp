#include <QApplication>
#include <QStyleFactory>

#include "main_window.h"
#include "platform/device_access.h"
#include "theme/theme.h"

int main(int argc, char* argv[]) {
    // Windows: this may be the short-lived elevated copy that opens a partition
    // for the real application (see platform/device_access.h). No Qt needed.
    int helper_exit_code = 0;
    if (platform::run_elevated_helper(&helper_exit_code)) return helper_exit_code;

    QApplication app(argc, argv);
    QApplication::setApplicationName("NTFS Visualizer");
    QApplication::setApplicationVersion(QStringLiteral(NTFS_VISUALIZER_VERSION));
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    Theme::loadFonts();

    MainWindow window;
    window.show();

    // Optional: open an image passed on the command line
    const QStringList args = QApplication::arguments();
    if (args.size() > 1) window.startImageLoad(args.at(1));

    return app.exec();
}
