#include "utils/format.h"

#include <QLocale>
#include <QPainter>
#include <QPixmap>

#include <cmath>

namespace fmt {

QString formatBytes(uint64_t size_bytes) {
    if (size_bytes == 0) return QStringLiteral("0 B");
    static const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
    int i = static_cast<int>(std::floor(std::log(static_cast<double>(size_bytes)) / std::log(1024.0)));
    i = std::max(0, std::min(i, 6));
    const double value = static_cast<double>(size_bytes) / std::pow(1024.0, i);
    return QStringLiteral("%1 %2").arg(QString::number(value, 'f', i == 0 ? 0 : 2), units[i]);
}

QString groupDigits(uint64_t value) {
    QString digits = QString::number(value);
    for (int i = digits.size() - 3; i > 0; i -= 3) digits.insert(i, QLatin1Char(','));
    return digits;
}

QIcon recolorIcon(const QIcon& icon, const QColor& color) {
    QPixmap pixmap = icon.pixmap(QSize(24, 24));
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();
    return QIcon(pixmap);
}

} // namespace fmt
