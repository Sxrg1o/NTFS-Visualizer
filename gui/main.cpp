#include <QApplication>
#include <QStyleFactory>

#include "main_window.h"
#include "theme/theme.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("NTFS Visualizer");
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    Theme::loadFonts();

    MainWindow window;
    window.show();

    // Optional: open an image passed on the command line
    const QStringList args = QApplication::arguments();
    if (args.size() > 1) window.startImageLoad(args.at(1));

    return app.exec();
}
