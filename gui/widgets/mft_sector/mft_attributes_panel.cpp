#include "widgets/mft_sector/mft_attributes_panel.h"

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "utils/format.h"

MFTAttributesPanel::MFTAttributesPanel(QWidget* parent) : QWidget(parent) {
    setObjectName("detailsPanel");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(15, 15, 15, 15);
    layout->setSpacing(10);

    auto* header = new QLabel(tr("ATTRIBUTES"), this);
    header->setObjectName("panelHeader");

    title_ = new QLabel(this);
    title_->setObjectName("detailsTitle");
    title_->setWordWrap(true);

    // Files with many streams have dozens of attributes: keep them scrollable
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* attributes_frame = new QWidget();
    attributes_layout_ = new QVBoxLayout(attributes_frame);
    attributes_layout_->setContentsMargins(0, 0, 0, 0);
    attributes_layout_->setSpacing(8);
    attributes_layout_->setAlignment(Qt::AlignTop);
    scroll->setWidget(attributes_frame);

    auto* index_frame = new QFrame(this);
    index_layout_ = new QVBoxLayout(index_frame);
    index_layout_->setContentsMargins(0, 10, 0, 0);
    index_layout_->setSpacing(8);

    view_entry_btn_ = createActionButton(tr("View Entry Structure →"));
    connect(view_entry_btn_, &QPushButton::clicked, this, [this] {
        if (current_) emit structureRequested(*current_);
    });

    layout->addWidget(header);
    layout->addWidget(title_);
    layout->addWidget(scroll, 1);
    security_btn_ = createActionButton(tr("View Security (Owner and Permissions) →"));
    connect(security_btn_, &QPushButton::clicked, this, [this] {
        if (current_) emit securityRequested(*current_);
    });

    layout->addWidget(view_entry_btn_);
    layout->addWidget(security_btn_);
    layout->addWidget(index_frame);

    clearDetails();
}

QPushButton* MFTAttributesPanel::createActionButton(const QString& text) {
    auto* button = new QPushButton(text);
    button->setObjectName("actionButton");
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

void MFTAttributesPanel::clearLayout(QVBoxLayout* layout) {
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

void MFTAttributesPanel::displayForEntry(const logic::MFTEntrySummary& entry) {
    current_ = entry;
    clearLayout(attributes_layout_);
    clearLayout(index_layout_);
    title_->setText(tr("Entry %1: %2").arg(entry.entry_number).arg(fmt::qs(entry.file_name)));

    for (const logic::AttributeSummary& attr : entry.attributes) {
        QString text = fmt::qs(attr.type_name);
        if (!attr.custom_name.empty()) text += QStringLiteral(" (%1)").arg(fmt::qs(attr.custom_name));
        if (attr.is_non_resident) text += tr(" (Non-resident)");
        if (attr.mft_entry != entry.entry_number) text += tr(" [in entry %1]").arg(attr.mft_entry);

        QPushButton* button = createActionButton(text + QStringLiteral(" →"));
        connect(button, &QPushButton::clicked, this, [this, attr] {
            if (current_) emit attributeRequested(*current_, attr);
        });
        attributes_layout_->addWidget(button);

        if (attr.type_code == ntfs::ATTR_INDEX_ROOT) {
            const QString name = fmt::qs(attr.custom_name);
            QPushButton* index_button = createActionButton(tr("View Index Tree (%1) →").arg(name.isEmpty() ? tr("Default") : name));
            connect(index_button, &QPushButton::clicked, this, [this, name] {
                if (current_) emit indexTreeRequested(*current_, name);
            });
            index_layout_->addWidget(index_button);
        }
    }
    view_entry_btn_->show();
    security_btn_->show();
}

void MFTAttributesPanel::clearDetails() {
    current_.reset();
    title_->setText(tr("Select an entry from the left"));
    clearLayout(attributes_layout_);
    clearLayout(index_layout_);
    view_entry_btn_->hide();
    security_btn_->hide();
}
