#pragma once


#include <QColor>
#include <QObject>
#include <QString>

#include "fs_analyzer/fat/fat_structures.h"
#include "theme/theme.h"

inline QString fatEntryText(fat::EntryType type, uint32_t raw) {
    switch (type) {
    case fat::EntryType::Free: return QObject::tr("Free");
    case fat::EntryType::Next: return QObject::tr("Next → %1").arg(raw);
    case fat::EntryType::EOC: return QObject::tr("End of chain");
    case fat::EntryType::Bad: return QObject::tr("Bad");
    case fat::EntryType::Reserved: return QObject::tr("Reserved");
    case fat::EntryType::ReadError: return QObject::tr("Read error");
    }
    return QString();
}

inline QColor fatEntryColor(fat::EntryType type) {
    const Theme::Colors& theme = Theme::colors();
    switch (type) {
    case fat::EntryType::Next: return theme.text;
    case fat::EntryType::Free: return theme.green;
    case fat::EntryType::EOC: return theme.blue;
    case fat::EntryType::Bad:
    case fat::EntryType::ReadError: return theme.red;
    case fat::EntryType::Reserved: return theme.orange;
    }
    return theme.text;
}

inline QString fatRawText(uint32_t raw, int hex_digits) {
    return "0x" + QStringLiteral("%1").arg(raw, hex_digits, 16, QLatin1Char('0')).toUpper();
}
