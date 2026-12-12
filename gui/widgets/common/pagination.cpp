#include "widgets/common/pagination.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStyle>

#include "theme/theme.h"
#include "utils/format.h"

PaginationControls::PaginationControls(bool show_last_button, QWidget* parent) : QFrame(parent) {
    setObjectName("paginationControls");
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);

    makeIcons();

    first_btn_ = new QPushButton(this);
    prev_btn_ = new QPushButton(this);
    next_btn_ = new QPushButton(this);
    last_btn_ = new QPushButton(this);
    input_ = new QLineEdit("1", this);
    input_->setFixedWidth(90);
    info_label_ = new QLabel(this);
    info_label_->setObjectName("pageLabel");

    first_btn_->setToolTip(tr("First"));
    prev_btn_->setToolTip(tr("Previous"));
    next_btn_->setToolTip(tr("Next"));
    last_btn_->setToolTip(tr("Last"));

    connect(first_btn_, &QPushButton::clicked, this, &PaginationControls::firstClicked);
    connect(prev_btn_, &QPushButton::clicked, this, &PaginationControls::prevClicked);
    connect(next_btn_, &QPushButton::clicked, this, &PaginationControls::nextClicked);
    connect(last_btn_, &QPushButton::clicked, this, &PaginationControls::lastClicked);
    connect(input_, &QLineEdit::returnPressed, this, [this] { emit inputSubmitted(input_->text()); });

    layout->addWidget(first_btn_);
    layout->addWidget(prev_btn_);
    layout->addWidget(input_);
    layout->addWidget(info_label_);
    layout->addWidget(next_btn_);
    layout->addWidget(last_btn_);
    layout->addStretch();
    last_btn_->setVisible(show_last_button);

    setButtonsEnabled(false, false, false, false);
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        makeIcons();
        setButtonsEnabled(first_btn_->isEnabled(), prev_btn_->isEnabled(), next_btn_->isEnabled(), last_btn_->isEnabled());
    });
}

void PaginationControls::makeIcons() {
    const QColor active = Theme::colors().text;
    const QColor disabled = Theme::colors().subtle;
    auto pair = [&](QStyle::StandardPixmap pixmap) {
        const QIcon icon = style()->standardIcon(pixmap);
        return IconPair{fmt::recolorIcon(icon, active), fmt::recolorIcon(icon, disabled)};
    };
    first_icons_ = pair(QStyle::SP_MediaSkipBackward);
    prev_icons_ = pair(QStyle::SP_MediaSeekBackward);
    next_icons_ = pair(QStyle::SP_MediaSeekForward);
    last_icons_ = pair(QStyle::SP_MediaSkipForward);
}

void PaginationControls::setButton(QPushButton* button, const IconPair& icons, bool enabled) {
    button->setEnabled(enabled);
    button->setIcon(enabled ? icons.active : icons.disabled);
}

void PaginationControls::setButtonsEnabled(bool first, bool prev, bool next, bool last) {
    setButton(first_btn_, first_icons_, first);
    setButton(prev_btn_, prev_icons_, prev);
    setButton(next_btn_, next_icons_, next);
    setButton(last_btn_, last_icons_, last);
}

void PaginationControls::setInputText(const QString& text) { input_->setText(text); }
void PaginationControls::setInputPlaceholder(const QString& text) { input_->setPlaceholderText(text); }
void PaginationControls::setInfoText(const QString& text) { info_label_->setText(text); }
QString PaginationControls::inputText() const { return input_->text(); }
