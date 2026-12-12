#include "theme/theme.h"

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include <QPalette>
#include <QRegularExpression>

namespace {

const char* kUiFamily = "IBM Plex Sans";
const char* kMonoFamily = "IBM Plex Mono";

QString css(const QColor& color) {
    return color.alpha() == 255 ? color.name() : color.name(QColor::HexArgb);
}

} // namespace

Theme& Theme::instance() {
    static Theme theme;
    return theme;
}

Theme::Theme() : colors_(darkColors()) {}

Theme::Colors Theme::darkColors() {
    Colors c;
    c.dark = true;
    c.bg = QColor("#121212");
    c.chrome = QColor("#161616");
    c.surface = QColor("#1b1b1b");
    c.surface2 = QColor("#242424");
    c.field = QColor("#141414");
    c.hover = QColor("#2b2b2b");
    c.border = QColor("#2e2e2e");
    c.borderStrong = QColor("#3d3d3d");
    c.text = QColor("#ececec");
    c.muted = QColor("#a3a3a3");
    c.subtle = QColor("#6e6e6e");
    c.accent = QColor("#f0a03c");
    c.accentHover = QColor("#f5b45e");
    c.onAccent = QColor("#1a1a1a");
    c.selection = QColor("#3d2e17");
    c.selectionText = QColor("#ffffff");
    c.blue = QColor("#78b4ff");
    c.green = QColor("#8ccf7e");
    c.yellow = QColor("#e8c35a");
    c.orange = QColor("#ff9e7a");
    c.red = QColor("#f2808a");
    c.purple = QColor("#c3a0ff");
    c.teal = QColor("#5ccfc0");
    return c;
}

Theme::Colors Theme::lightColors() {
    Colors c;
    c.dark = false;
    c.bg = QColor("#f6f5f2");
    c.chrome = QColor("#fbfaf8");
    c.surface = QColor("#ffffff");
    c.surface2 = QColor("#f1efea");
    c.field = QColor("#ffffff");
    c.hover = QColor("#ebe8e1");
    c.border = QColor("#e2ded6");
    c.borderStrong = QColor("#cfc9be");
    c.text = QColor("#1f1d1a");
    c.muted = QColor("#6b665e");
    c.subtle = QColor("#a39e95");
    c.accent = QColor("#a35a08");
    c.accentHover = QColor("#8a4c06");
    c.onAccent = QColor("#ffffff");
    c.selection = QColor("#f5e3c6");
    c.selectionText = QColor("#1f1d1a");
    c.blue = QColor("#1f5fbf");
    c.green = QColor("#2f7a2a");
    c.yellow = QColor("#80600a");
    c.orange = QColor("#b0461f");
    c.red = QColor("#b3263d");
    c.purple = QColor("#7140b8");
    c.teal = QColor("#0f766e");
    return c;
}

void Theme::loadFonts() {
    const QStringList files = {
        "IBMPlexSans-Regular", "IBMPlexSans-Medium", "IBMPlexSans-SemiBold", "IBMPlexSans-Bold",
        "IBMPlexMono-Regular", "IBMPlexMono-Medium", "IBMPlexMono-SemiBold",
    };
    for (const QString& file : files) {
        if (QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fonts/%1.ttf").arg(file)) < 0) {
            qWarning("Couldn't load font %s", qPrintable(file));
        }
    }
    QFont font(kUiFamily);
    font.setPointSize(10);
    font.setStyleHint(QFont::SansSerif);
    QApplication::setFont(font);
}

QFont Theme::monoFont(int point_size) {
    QFont font(kMonoFamily);
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    font.setPointSize(point_size);
    return font;
}

QColor Theme::mix(const QColor& base, const QColor& over, double amount) {
    const double keep = 1.0 - amount;
    return QColor::fromRgbF(static_cast<float>(base.redF() * keep + over.redF() * amount),
                            static_cast<float>(base.greenF() * keep + over.greenF() * amount),
                            static_cast<float>(base.blueF() * keep + over.blueF() * amount));
}

void Theme::apply(Mode mode) {
    mode_ = mode;
    colors_ = mode == Mode::Dark ? darkColors() : lightColors();
    const Colors& c = colors_;

    QPalette palette;
    palette.setColor(QPalette::Window, c.bg);
    palette.setColor(QPalette::WindowText, c.text);
    palette.setColor(QPalette::Base, c.surface);
    palette.setColor(QPalette::AlternateBase, c.surface2);
    palette.setColor(QPalette::Text, c.text);
    palette.setColor(QPalette::Button, c.surface2);
    palette.setColor(QPalette::ButtonText, c.text);
    palette.setColor(QPalette::BrightText, c.accent);
    palette.setColor(QPalette::Highlight, c.selection);
    palette.setColor(QPalette::HighlightedText, c.selectionText);
    palette.setColor(QPalette::PlaceholderText, c.subtle);
    palette.setColor(QPalette::ToolTipBase, c.surface2);
    palette.setColor(QPalette::ToolTipText, c.text);
    palette.setColor(QPalette::Link, c.accent);
    palette.setColor(QPalette::Light, c.borderStrong);
    palette.setColor(QPalette::Midlight, c.border);
    palette.setColor(QPalette::Mid, c.border);
    palette.setColor(QPalette::Dark, c.chrome);
    palette.setColor(QPalette::Shadow, Qt::black);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        palette.setColor(QPalette::Disabled, role, c.subtle);
    }
    QApplication::setPalette(palette);
    qApp->setStyleSheet(buildStyleSheet());
    emit changed();
}

QString Theme::buildStyleSheet() const {
    QFile file(":/assets/styles.css");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning("Error finding the stylesheet resource");
        return {};
    }
    QString sheet = QString::fromUtf8(file.readAll());

    const Colors& c = colors_;
    const double tint = c.dark ? 0.16 : 0.10;
    const QHash<QString, QString> tokens = {
        {"bg", css(c.bg)}, {"chrome", css(c.chrome)}, {"surface", css(c.surface)}, {"surface2", css(c.surface2)},
        {"field", css(c.field)}, {"hover", css(c.hover)}, {"border", css(c.border)}, {"borderStrong", css(c.borderStrong)},
        {"text", css(c.text)}, {"muted", css(c.muted)}, {"subtle", css(c.subtle)},
        {"accent", css(c.accent)}, {"accentHover", css(c.accentHover)}, {"onAccent", css(c.onAccent)},
        {"accentSoft", css(mix(c.surface, c.accent, c.dark ? 0.14 : 0.10))},
        {"selection", css(c.selection)}, {"selectionText", css(c.selectionText)},
        {"value", css(c.dark ? c.yellow : c.orange)},
        {"tintHeader", css(mix(c.surface, c.green, tint))},
        {"tintResident", css(mix(c.surface, c.blue, tint))},
        {"tintNonResident", css(mix(c.surface, c.orange, tint))},
        {"uiFont", QStringLiteral("\"%1\"").arg(kUiFamily)},
        {"monoFont", QStringLiteral("\"%1\"").arg(kMonoFamily)},
    };
    static const QRegularExpression placeholder("@([A-Za-z0-9]+)@");
    QString result;
    result.reserve(sheet.size());
    qsizetype last = 0;
    for (auto it = placeholder.globalMatch(sheet); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        result += QStringView(sheet).mid(last, match.capturedStart() - last);
        const QString key = match.captured(1);
        if (tokens.contains(key)) {
            result += tokens.value(key);
        } else {
            qWarning("Unknown stylesheet token @%s@", qPrintable(key));
        }
        last = match.capturedEnd();
    }
    result += QStringView(sheet).mid(last);
    return result;
}
