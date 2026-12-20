#include "widgets/mft_sector/views/attribute_view.h"

#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include "utils/format.h"

namespace {

class ValueLabel : public QLabel {
public:
    explicit ValueLabel(const QString& text, QWidget* parent = nullptr) : QLabel(text, parent) {
        setObjectName("valueLabel");
        setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
};

QString attributeFlagsText(uint16_t flags) {
    QStringList names;
    if (flags & ntfs::ATTR_COMPRESSED) names << QObject::tr("Compressed");
    if (flags & ntfs::ATTR_ENCRYPTED) names << QObject::tr("Encrypted");
    if (flags & ntfs::ATTR_SPARSE) names << QObject::tr("Sparse");
    QString text = QStringLiteral("0x%1").arg(flags, 4, 16, QLatin1Char('0')).toUpper().replace("0X", "0x");
    return names.isEmpty() ? text : text + " (" + names.join(", ") + ")";
}

} // namespace

/***** Structured view *****/

StructuredAttributeView::StructuredAttributeView(QWidget* parent) : QFrame(parent) {
    setObjectName("structuredAttributeView");
    layout_ = new QVBoxLayout(this);
    layout_->setContentsMargins(10, 10, 10, 10);
    layout_->setSpacing(15);
    layout_->setAlignment(Qt::AlignTop);
}

void StructuredAttributeView::clearView() {
    while (QLayoutItem* item = layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
    fields_.clear();
}

bool StructuredAttributeView::updateView(const logic::MFTEntrySummary& entry, const logic::AttributeDetail& detail) {
    clearView();
    buildMainHeader(entry, detail.summary);
    buildAttributeHeader(detail.summary);
    if (detail.structured) {
        fields_ = detail.fields;
        renderContent(fields_);
        return true;
    }
    auto* label = new QLabel(tr("No structured view for %1: its content is shown in the hex view.")
                                 .arg(fmt::qs(detail.summary.type_name)), this);
    layout_->addWidget(label);
    return false;
}

void StructuredAttributeView::buildMainHeader(const logic::MFTEntrySummary& entry, const logic::AttributeSummary& summary) {
    auto* card = new QWidget(this);
    card->setObjectName("attrHeaderCard");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(10, 10, 10, 10);

    QString title = tr("Attribute: %1").arg(fmt::qs(summary.type_name));
    if (!summary.custom_name.empty()) title += QStringLiteral(" (%1)").arg(fmt::qs(summary.custom_name));
    auto* title_label = new QLabel(title, card);
    title_label->setObjectName("viewTitle");
    auto* subtitle = new QLabel(tr("MFT Entry: %1 (%2)").arg(entry.entry_number).arg(fmt::qs(entry.file_name)), card);
    subtitle->setObjectName("viewSubtitle");
    layout->addWidget(title_label);
    layout->addWidget(subtitle);
    layout_->addWidget(card);
}

QGridLayout* StructuredAttributeView::createSectionCard(const QString& title) {
    auto* card = new QFrame(this);
    card->setObjectName("sectionCard");
    auto* layout = new QVBoxLayout(card);
    layout->setSpacing(8);
    auto* title_label = new QLabel(title, card);
    title_label->setObjectName("sectionTitle");
    layout->addWidget(title_label);

    auto* grid = new QGridLayout();
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    grid->setHorizontalSpacing(20);
    grid->setVerticalSpacing(5);
    layout->addLayout(grid);
    layout_->addWidget(card);
    return grid;
}

void StructuredAttributeView::buildAttributeHeader(const logic::AttributeSummary& s) {
    QGridLayout* grid = createSectionCard(tr("Attribute Header Information"));
    auto add = [&](int row, int col, const QString& label, const QString& value) {
        grid->addWidget(new QLabel(label), row, col);
        grid->addWidget(new ValueLabel(value), row, col + 1);
    };
    add(0, 0, tr("Type Code:"), QStringLiteral("0x%1 (%2)").arg(s.type_code, 2, 16, QLatin1Char('0')).toUpper().replace("0X", "0x").arg(fmt::qs(s.type_name)));
    add(0, 2, tr("Resident:"), s.is_non_resident ? tr("No") : tr("Yes"));
    add(1, 0, tr("Record Length:"), tr("%1 bytes").arg(s.length));
    add(1, 2, tr("Name Length:"), tr("%1 characters").arg(s.name_length));
    add(2, 0, tr("Flags:"), attributeFlagsText(s.flags));
    add(2, 2, tr("Attribute ID:"), QString::number(s.attr_id));
    add(3, 0, tr("Content Size:"), tr("%1 bytes").arg(fmt::groupDigits(s.data_size)));
    add(3, 2, tr("Stored in Entry:"), QString::number(s.mft_entry));
}

void StructuredAttributeView::renderContent(const std::vector<logic::AttributeField>& fields) {
    auto* card = new QFrame(this);
    card->setObjectName("sectionCard");
    auto* layout = new QVBoxLayout(card);
    auto* title = new QLabel(tr("Attribute Content"), card);
    title->setObjectName("sectionTitle");
    layout->addWidget(title);

    auto* table = new QTableWidget(card);
    table->setObjectName("contentTableView");
    table->setColumnCount(4);
    table->setHorizontalHeaderLabels({tr("Field"), tr("Value"), tr("Description"), tr("Byte Range")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setFocusPolicy(Qt::NoFocus);
    table->verticalHeader()->setVisible(false);
    table->setShowGrid(false);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table->setToolTip(tr("Click a field to locate its bytes in the hex view"));

    std::vector<int> row_field;
    std::string group;
    for (size_t i = 0; i < fields.size(); i++) {
        if (!fields[i].group.empty() && fields[i].group != group) row_field.push_back(-1);
        group = fields[i].group;
        row_field.push_back(static_cast<int>(i));
    }

    table->setRowCount(static_cast<int>(row_field.size()));
    for (int row = 0; row < static_cast<int>(row_field.size()); row++) {
        const int index = row_field[static_cast<size_t>(row)];
        if (index < 0) {
            auto* title = new QTableWidgetItem(fmt::qs(fields[static_cast<size_t>(row_field[row + 1])].group));
            QFont font = title->font();
            font.setBold(true);
            title->setFont(font);
            title->setFlags(Qt::ItemIsEnabled);
            table->setItem(row, 0, title);
            table->setSpan(row, 0, 1, 4);
            continue;
        }
        const auto& field = fields[static_cast<size_t>(index)];
        const QString range = field.size > 1 ? QStringLiteral("%1 - %2").arg(field.offset).arg(field.offset + field.size - 1)
                                             : QString::number(field.offset);
        auto* value = new QTableWidgetItem(fmt::qs(field.value));
        auto* desc = new QTableWidgetItem(fmt::qs(field.description));
        auto* range_item = new QTableWidgetItem(range);
        value->setTextAlignment(Qt::AlignCenter);
        desc->setTextAlignment(Qt::AlignCenter);
        range_item->setTextAlignment(Qt::AlignCenter);
        table->setItem(row, 0, new QTableWidgetItem(fmt::qs(field.name)));
        table->setItem(row, 1, value);
        table->setItem(row, 2, desc);
        table->setItem(row, 3, range_item);
    }
    connect(table, &QTableWidget::itemClicked, this, [this, row_field](QTableWidgetItem* item) {
        const int row = item->row();
        if (row < 0 || row >= static_cast<int>(row_field.size()) || row_field[static_cast<size_t>(row)] < 0) return;
        const auto& field = fields_[static_cast<size_t>(row_field[static_cast<size_t>(row)])];
        emit fieldSelected(field.offset, field.size);
    });

    layout->addWidget(table);
    layout_->addWidget(card, 1);
}

/***** Attribute view *****/

AttributeView::AttributeView(QWidget* parent) : QWidget(parent) {
    setObjectName("attributeView");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(5);

    auto* top = new QHBoxLayout();
    auto* back = new QPushButton(tr("← Back"), this);
    back->setObjectName("actionButton");
    connect(back, &QPushButton::clicked, this, &AttributeView::backRequested);
    toggle_button_ = new QPushButton(tr("View Raw"), this);
    toggle_button_->setCheckable(true);
    toggle_button_->setEnabled(false);
    connect(toggle_button_, &QPushButton::clicked, this, &AttributeView::toggleView);
    top->addWidget(back);
    top->addStretch();
    top->addWidget(toggle_button_);

    stack_ = new QStackedWidget(this);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    structured_view_ = new StructuredAttributeView();
    scroll->setWidget(structured_view_);
    hex_view_ = new HexView(this);
    stack_->addWidget(scroll);
    stack_->addWidget(hex_view_);
    connect(structured_view_, &StructuredAttributeView::fieldSelected, this, &AttributeView::onFieldSelected);

    layout->addLayout(top);
    layout->addWidget(stack_, 1);
}

void AttributeView::loadData(const logic::MFTEntrySummary& entry, const logic::AttributeDetail& detail, HexView::Fetcher fetcher) {
    const bool structured = structured_view_->updateView(entry, detail);
    hex_view_->loadDataPaginated(std::move(fetcher), detail.total_size,
        makeColorRanges(detail.fields,
                        [](const logic::AttributeField& f) { return f.offset; },
                        [](const logic::AttributeField& f) { return f.size; }));

    // Fields far from the start (an entry of $SDS): open the hex view on them
    if (!detail.fields.empty() && detail.fields.front().offset >= HexView::PAGE_SIZE) {
        hex_view_->highlightRange(detail.fields.front().offset, detail.fields.front().size);
    }

    // The structured page always shows the header information; the hex view the content
    toggle_button_->setEnabled(true);
    toggle_button_->setChecked(!structured);
    toggle_button_->setText(structured ? tr("View Raw") : tr("View Structured"));
    stack_->setCurrentIndex(structured ? 0 : 1);
}

void AttributeView::toggleView() {
    const bool raw = toggle_button_->isChecked();
    stack_->setCurrentWidget(raw ? static_cast<QWidget*>(hex_view_) : stack_->widget(0));
    toggle_button_->setText(raw ? tr("View Structured") : tr("View Raw"));
}

void AttributeView::onFieldSelected(uint64_t offset, uint64_t size) {
    hex_view_->highlightRange(offset, size);
    stack_->setCurrentWidget(hex_view_);
    toggle_button_->setChecked(true);
    toggle_button_->setText(tr("View Structured"));
}
