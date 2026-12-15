#include "widgets/mft_sector/views/structured/special_structure_widgets.h"

#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "utils/format.h"

namespace {

QString hexValue(uint64_t value, int width = 0) {
    return QStringLiteral("0x%1").arg(value, width, 16, QLatin1Char('0')).toUpper().replace("0X", "0x");
}

QString entryFlags(uint16_t flags) {
    QStringList names;
    if (flags & ntfs::MFT_INUSE) names << QObject::tr("In use");
    if (flags & ntfs::MFT_DIR) names << QObject::tr("Directory");
    if (flags & 0x0004) names << QObject::tr("Extension ($Extend)");
    if (flags & 0x0008) names << QObject::tr("View index");
    return hexValue(flags, 4) + (names.isEmpty() ? QString() : " (" + names.join(", ") + ")");
}

QString attributeFlags(uint16_t flags) {
    QStringList names;
    if (flags & ntfs::ATTR_COMPRESSED) names << QObject::tr("Compressed");
    if (flags & ntfs::ATTR_ENCRYPTED) names << QObject::tr("Encrypted");
    if (flags & ntfs::ATTR_SPARSE) names << QObject::tr("Sparse");
    return hexValue(flags, 4) + (names.isEmpty() ? QString() : " (" + names.join(", ") + ")");
}

} // namespace

/***** Collapsible block *****/

CollapsibleBlock::CollapsibleBlock(const QString& identifier, QWidget* parent) : QFrame(parent), identifier_(identifier) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    header_btn_ = new QPushButton(this);
    header_btn_->setCheckable(true);
    header_btn_->setChecked(true);
    header_btn_->setCursor(Qt::PointingHandCursor);
    header_btn_->setStyleSheet("text-align: left; padding: 10px;");

    content_frame_ = new QFrame(this);
    content_layout_ = new QFormLayout(content_frame_);
    content_layout_->setContentsMargins(15, 10, 15, 10);
    content_layout_->setSpacing(8);
    content_layout_->setLabelAlignment(Qt::AlignLeft);
    content_layout_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    content_frame_->setObjectName("collapsibleContent");

    layout->addWidget(header_btn_);
    layout->addWidget(content_frame_);
    connect(header_btn_, &QPushButton::toggled, this, [this](bool checked) {
        content_frame_->setVisible(checked);
        updateHeader();
    });
    setMouseTracking(true);
}

void CollapsibleBlock::setHeaderText(const QString& title, uint64_t size) {
    title_ = tr("%1 (%2 bytes)").arg(title).arg(size);
    updateHeader();
}

void CollapsibleBlock::updateHeader() {
    header_btn_->setText((header_btn_->isChecked() ? QStringLiteral("▼ ") : QStringLiteral("► ")) + title_);
}

void CollapsibleBlock::addDetailRow(const QString& label, const QString& value) {
    auto* value_label = new QLabel(value);
    value_label->setWordWrap(true);
    value_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    content_layout_->addRow(new QLabel(label), value_label);
}

void CollapsibleBlock::enterEvent(QEnterEvent* event) {
    emit hovered(true, identifier_);
    QFrame::enterEvent(event);
}

void CollapsibleBlock::leaveEvent(QEvent* event) {
    emit hovered(false, identifier_);
    QFrame::leaveEvent(event);
}

/***** Header *****/

MFTHeaderWidget::MFTHeaderWidget(const logic::MFTEntryLayout& layout, QWidget* parent) : CollapsibleBlock("header", parent) {
    setObjectName("MFTHeaderBlock");
    const ntfs::MFTEntryHeader& h = layout.header;
    setHeaderText(tr("File Record Header"), h.first_attr_off);

    const char* sig = reinterpret_cast<const char*>(&h.signature);
    addDetailRow(tr("Signature:"), QString::fromLatin1(sig, 4));
    addDetailRow(tr("Fixup Array:"), tr("offset %1, %2 entries (%3)")
                     .arg(h.fixup_off).arg(h.fixup_entries)
                     .arg(layout.fixup_ok ? tr("all sectors verified") : tr("MISMATCH: record may be corrupt")));
    addDetailRow(tr("$LogFile Sequence Number:"), QString::number(h.LSN));
    addDetailRow(tr("Sequence Number:"), QString::number(h.sequence_value));
    addDetailRow(tr("Hard Link Count:"), QString::number(h.link_count));
    addDetailRow(tr("First Attribute Offset:"), QString::number(h.first_attr_off));
    addDetailRow(tr("Flags:"), entryFlags(h.flags));
    addDetailRow(tr("Used Size:"), tr("%1 bytes").arg(h.used_size));
    addDetailRow(tr("Allocated Size:"), tr("%1 bytes").arg(h.alloc_size));
    const uint64_t base = ntfs::mft_ref_entry(h.base_reference);
    addDetailRow(tr("Base Record:"), base ? tr("Entry %1 (this is an extension record)").arg(base) : tr("0 (this is a base record)"));
    addDetailRow(tr("Next Attribute ID:"), QString::number(h.next_attr_id));
    if (h.fixup_off >= 48) addDetailRow(tr("Record Number:"), QString::number(h.record_number));
}

/***** Attribute *****/

AttributeLayoutWidget::AttributeLayoutWidget(const QString& identifier, const logic::AttributeLayout& attr, QWidget* parent)
    : CollapsibleBlock(identifier, parent) {
    const bool resident = attr.header.resident_flag == 0;
    QString type = fmt::qs(attr.name);
    if (!attr.custom_name.empty()) type += QStringLiteral(" \"%1\"").arg(fmt::qs(attr.custom_name));
    setObjectName(resident ? "ResidentAttributeBlock" : "NonResidentAttributeBlock");
    setToolTip(tr("Attribute Type: %1").arg(type));
    setHeaderText(QStringLiteral("%1 (%2)").arg(type, resident ? tr("Resident") : tr("Non-resident")), attr.header.length);

    addDetailRow(tr("Offset in Entry:"), QString::number(attr.offset));
    addDetailRow(tr("Type Code:"), hexValue(attr.header.type));
    addDetailRow(tr("Length:"), tr("%1 bytes").arg(attr.header.length));
    addDetailRow(tr("Attribute ID:"), QString::number(attr.header.attr_id));
    addDetailRow(tr("Name Length:"), tr("%1 characters (offset %2)").arg(attr.header.name_length).arg(attr.header.name_off));
    addDetailRow(tr("Flags:"), attributeFlags(attr.header.flags));
    if (resident) {
        addDetailRow(tr("Content:"), tr("%1 bytes at offset %2 of the attribute").arg(attr.content_size).arg(attr.content_offset));
    } else {
        addDetailRow(tr("VCN Range:"), QStringLiteral("%1 - %2").arg(attr.vcn_start).arg(attr.vcn_end));
        addDetailRow(tr("Runlist Offset:"), QString::number(attr.runlist_offset));
        addDetailRow(tr("Sizes:"), tr("actual %1, allocated %2, initialized %3")
                         .arg(fmt::groupDigits(attr.content_size), fmt::groupDigits(attr.alloc_size), fmt::groupDigits(attr.init_size)));
    }

    if (!attr.data_runs.empty()) {
        QList<QStringList> rows;
        int i = 1;
        for (const ntfs::DataRun& run : attr.data_runs) {
            rows.append({QString::number(i++), QString::number(run.vcn_start),
                         run.is_sparse ? tr("-") : QString::number(run.cluster_offset),
                         QString::number(run.cluster_count), run.is_sparse ? tr("Yes") : tr("No")});
        }
        addSpecialPanel(tr("See cluster mapping (%1 fragments)").arg(rows.size()), tr("Cluster Runlist"),
                        {tr("Fragment"), tr("First VCN"), tr("First Cluster (LCN)"), tr("Length"), tr("Sparse")}, rows);
    }

    if (!attr.attribute_list.empty()) {
        QList<QStringList> rows;
        std::vector<uint64_t> refs;
        for (const auto& item : attr.attribute_list) {
            rows.append({fmt::qs(item.type_name), fmt::qs(item.name), QString::number(item.mft_reference),
                         QString::number(item.start_vcn), QString::number(item.id)});
            refs.push_back(item.mft_reference);
        }
        addSpecialPanel(tr("See attribute list (%1 entries)").arg(rows.size()), tr("Attribute List Entries (double-click to open the entry)"),
                        {tr("Attribute"), tr("Name"), tr("MFT Entry"), tr("Start VCN"), tr("ID")}, rows,
                        [this, refs](int row) {
                            if (row >= 0 && row < static_cast<int>(refs.size())) emit entryRequested(refs[static_cast<size_t>(row)]);
                        });
    }
}

void AttributeLayoutWidget::addSpecialPanel(const QString& button_text, const QString& title, const QStringList& headers,
                                            const QList<QStringList>& rows, std::function<void(int)> on_double_click) {
    auto* button = new QPushButton(button_text);
    button->setObjectName("ctaButton");
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    content_layout_->addRow(button);

    auto* panel = new QWidget();
    panel->setObjectName("SpecialDataPanel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* title_label = new QLabel(title, panel);
    title_label->setObjectName("blockTitle");

    auto* table = new QTableWidget(panel);
    table->setObjectName("specialDataTable");
    table->setColumnCount(static_cast<int>(headers.size()));
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setRowCount(static_cast<int>(rows.size()));
    for (int r = 0; r < rows.size(); r++) {
        for (int c = 0; c < rows[r].size(); c++) {
            auto* item = new QTableWidgetItem(rows[r][c]);
            item->setTextAlignment(Qt::AlignCenter);
            table->setItem(r, c, item);
        }
    }
    if (on_double_click) {
        connect(table, &QTableWidget::cellDoubleClicked, this, [on_double_click](int row, int) { on_double_click(row); });
    }

    const int header_height = table->horizontalHeader()->sizeHint().height();
    const int row_height = rows.isEmpty() ? 30 : table->rowHeight(0);
    const int visible_rows = std::min<int>(static_cast<int>(rows.size()), 15);
    table->setFixedHeight(header_height + visible_rows * row_height + 6);

    layout->addWidget(title_label);
    layout->addWidget(table);
    panel->setVisible(false);
    content_layout_->addRow(panel);
    connect(button, &QPushButton::toggled, panel, &QWidget::setVisible);
}

SimpleBlockWidget::SimpleBlockWidget(const QString& object_name, const QString& text, QWidget* parent) : QFrame(parent) {
    setObjectName(object_name);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(15, 15, 15, 15);
    auto* label = new QLabel(text, this);
    label->setAlignment(Qt::AlignCenter);
    layout->addWidget(label);
}
