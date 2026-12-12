#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

#include <cstdint>
#include <string>

namespace fmt {

// "1.5 MB" style sizes
QString formatBytes(uint64_t size_bytes);
// "1,234,567"
QString groupDigits(uint64_t value);
inline QString qs(const std::string& s) { return QString::fromStdString(s); }

// Recolors a monochrome style icon (used for the pagination buttons)
QIcon recolorIcon(const QIcon& icon, const QColor& color);

} // namespace fmt
