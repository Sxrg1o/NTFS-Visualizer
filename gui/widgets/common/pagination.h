#pragma once

#include <QFrame>
#include <QIcon>

class QLabel;
class QLineEdit;
class QPushButton;

// First / previous / [input] / next / last controls shared by the paginated views.
class PaginationControls : public QFrame {
    Q_OBJECT
public:
    explicit PaginationControls(bool show_last_button, QWidget* parent = nullptr);

    void setButtonsEnabled(bool first, bool prev, bool next, bool last);
    void setInputText(const QString& text);
    void setInputPlaceholder(const QString& text);
    void setInfoText(const QString& text);
    QString inputText() const;

signals:
    void firstClicked();
    void prevClicked();
    void nextClicked();
    void lastClicked();
    void inputSubmitted(const QString& text);

private:
    struct IconPair { QIcon active, disabled; };
    void setButton(QPushButton* button, const IconPair& icons, bool enabled);
    void makeIcons();

    QPushButton* first_btn_;
    QPushButton* prev_btn_;
    QPushButton* next_btn_;
    QPushButton* last_btn_;
    QLineEdit* input_;
    QLabel* info_label_;
    IconPair first_icons_, prev_icons_, next_icons_, last_icons_;
};
