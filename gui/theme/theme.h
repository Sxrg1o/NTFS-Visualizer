#ifndef GUI_THEME_THEME_H
#define GUI_THEME_THEME_H

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>

// Application theme ("Graphite & Amber"), in a dark and a light variant.
//
// Every color the interface uses comes from here: the stylesheet
// (assets/styles.css is a template with @token@ placeholders), the QPalette
// (used by delegates and default item colors) and the widgets that paint
// themselves. Widgets read Theme::colors() when they paint; those that cache
// colors (item brushes, icons) listen to Theme::changed().
class Theme : public QObject {
    Q_OBJECT
public:
    enum class Mode { Dark, Light };

    struct Colors {
        bool dark = true;
        // Surfaces, from back to front
        QColor bg, chrome, surface, surface2, field, hover;
        QColor border, borderStrong;
        // Text
        QColor text, muted, subtle;
        // Accent (selected tab, primary buttons, highlighted bytes)
        QColor accent, accentHover, onAccent;
        // Selected rows in tables and trees
        QColor selection, selectionText;
        // Semantic colors: hex view field ranges, flags, cluster map, ...
        // Pastel in dark mode, deeper (4.5:1 on white) in light mode.
        QColor blue, green, yellow, orange, red, purple, teal;
    };

    static Theme& instance();
    static const Colors& colors() { return instance().colors_; }

    // Loads the bundled IBM Plex fonts and sets the application font. Call once
    // after creating the QApplication.
    static void loadFonts();
    static QFont monoFont(int point_size);
    // Color between `base` (amount 0) and `over` (amount 1)
    static QColor mix(const QColor& base, const QColor& over, double amount);

    Mode mode() const { return mode_; }
    QString modeName() const { return mode_ == Mode::Dark ? QStringLiteral("dark") : QStringLiteral("light"); }
    // Applies palette + stylesheet to the whole application and emits changed()
    void apply(Mode mode);

signals:
    void changed();

private:
    Theme();
    static Colors darkColors();
    static Colors lightColors();
    QString buildStyleSheet() const;

    Mode mode_ = Mode::Dark;
    Colors colors_;
};

#endif // GUI_THEME_THEME_H
