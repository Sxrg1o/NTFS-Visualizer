#include "widgets/mft_sector/views/security_view.h"

#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

#include "utils/format.h"

namespace {

QString accountText(const logic::AccountDetail& account) {
    if (account.sid.empty()) return QObject::tr("None");
    if (account.name.empty()) return fmt::qs(account.sid);
    return QStringLiteral("%1 (%2)").arg(fmt::qs(account.name), fmt::qs(account.sid));
}

QLabel* valueLabel(QWidget* parent) {
    auto* label = new QLabel(parent);
    label->setObjectName("valueLabel");
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setWordWrap(true);
    return label;
}

QFrame* sectionCard(QVBoxLayout* layout, const QString& title, QVBoxLayout*& card_layout) {
    auto* card = new QFrame();
    card->setObjectName("sectionCard");
    card_layout = new QVBoxLayout(card);
    card_layout->setSpacing(8);
    auto* title_label = new QLabel(title, card);
    title_label->setObjectName("sectionTitle");
    card_layout->addWidget(title_label);
    layout->addWidget(card);
    return card;
}

} // namespace

SecurityView::SecurityView(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(5);

    auto* top = new QHBoxLayout();
    auto* back = new QPushButton(tr("← Back"), this);
    back->setObjectName("actionButton");
    connect(back, &QPushButton::clicked, this, &SecurityView::backRequested);
    auto* bytes = new QPushButton(tr("View Bytes →"), this);
    bytes->setObjectName("actionButton");
    bytes->setToolTip(tr("The descriptor field by field, with its bytes"));
    connect(bytes, &QPushButton::clicked, this, &SecurityView::bytesRequested);
    top->addWidget(back);
    top->addStretch();
    top->addWidget(bytes);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QFrame();
    content->setObjectName("structuredAttributeView");
    auto* content_layout = new QVBoxLayout(content);
    content_layout->setContentsMargins(10, 10, 10, 10);
    content_layout->setSpacing(15);
    content_layout->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);

    auto* header = new QWidget(content);
    header->setObjectName("attrHeaderCard");
    auto* header_layout = new QVBoxLayout(header);
    header_layout->setContentsMargins(10, 10, 10, 10);
    title_ = new QLabel(header);
    title_->setObjectName("viewTitle");
    subtitle_ = new QLabel(header);
    subtitle_->setObjectName("viewSubtitle");
    header_layout->addWidget(title_);
    header_layout->addWidget(subtitle_);
    content_layout->addWidget(header);

    QVBoxLayout* card_layout = nullptr;
    sectionCard(content_layout, tr("Security Descriptor"), card_layout);
    auto* grid = new QGridLayout();
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(20);
    grid->setVerticalSpacing(5);
    card_layout->addLayout(grid);
    int row = 0;
    auto add = [&](const QString& label) {
        QLabel* value = valueLabel(content);
        grid->addWidget(new QLabel(label), row, 0, Qt::AlignTop);
        grid->addWidget(value, row++, 1);
        return value;
    };
    owner_ = add(tr("Owner:"));
    group_ = add(tr("Group:"));
    source_ = add(tr("Stored in:"));
    security_id_ = add(tr("Security ID:"));
    control_ = add(tr("Control:"));

    dacl_ = createAclCard(content_layout, tr("Permissions (DACL)"));
    sacl_ = createAclCard(content_layout, tr("Auditing and Integrity (SACL)"));
    content_layout->addStretch();
    connect(dacl_.table, &QTableWidget::itemSelectionChanged, this, [this] { showRights(dacl_, detail_.dacl); });
    connect(sacl_.table, &QTableWidget::itemSelectionChanged, this, [this] { showRights(sacl_, detail_.sacl); });

    layout->addLayout(top);
    layout->addWidget(scroll, 1);
}

SecurityView::AclCard SecurityView::createAclCard(QVBoxLayout* layout, const QString& title) {
    QVBoxLayout* card_layout = nullptr;
    QFrame* frame = sectionCard(layout, title, card_layout);

    AclCard card;
    card.note = new QLabel(frame);
    card.note->setWordWrap(true);

    card.table = new QTableWidget(frame);
    card.table->setObjectName("contentTableView");
    card.table->setColumnCount(5);
    card.table->setHorizontalHeaderLabels({tr("Type"), tr("Account"), tr("Access"), tr("Applies To"), tr("Inherited")});
    card.table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    card.table->setSelectionMode(QAbstractItemView::SingleSelection);
    card.table->setSelectionBehavior(QAbstractItemView::SelectRows);
    card.table->setFocusPolicy(Qt::NoFocus);
    card.table->setShowGrid(false);
    card.table->verticalHeader()->setVisible(false);
    card.table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    card.table->verticalHeader()->setDefaultSectionSize(card.table->fontMetrics().height() + 18);
    card.table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    card.table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    card.table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    card.table->setToolTip(tr("Select a row to see every right of its mask"));

    card.rights = new QLabel(frame);
    card.rights->setObjectName("descriptionLabel");
    card.rights->setWordWrap(true);
    card.rights->setTextInteractionFlags(Qt::TextSelectableByMouse);

    card_layout->addWidget(card.note);
    card_layout->addWidget(card.table);
    card_layout->addWidget(card.rights);
    return card;
}

void SecurityView::loadData(const logic::MFTEntrySummary& entry, const logic::SecurityDetail& detail) {
    detail_ = detail;
    title_->setText(tr("Security"));
    subtitle_->setText(tr("MFT Entry: %1 (%2)").arg(entry.entry_number).arg(fmt::qs(entry.file_name)));

    owner_->setText(accountText(detail_.owner));
    group_->setText(accountText(detail_.group));
    source_->setText(fmt::qs(detail_.source));
    security_id_->setText(detail_.security_id ? QString::number(detail_.security_id) : tr("0 (not in $Secure)"));
    control_->setText(fmt::qs(detail_.control));

    fillAcl(dacl_, detail_.dacl);
    fillAcl(sacl_, detail_.sacl);
}

void SecurityView::fillAcl(const AclCard& card, const logic::AclDetail& acl) {
    card.note->setText(fmt::qs(acl.note));
    card.note->setVisible(!acl.note.empty());

    QTableWidget* table = card.table;
    table->clearSelection();
    table->setRowCount(static_cast<int>(acl.entries.size()));
    for (int row = 0; row < table->rowCount(); row++) {
        const logic::AceDetail& ace = acl.entries[static_cast<size_t>(row)];
        auto* type = new QTableWidgetItem(fmt::qs(ace.type));
        if (ace.type.rfind("Deny", 0) == 0) {
            QFont font = type->font();
            font.setBold(true);
            type->setFont(font);
        }
        table->setItem(row, 0, type);
        table->setItem(row, 1, new QTableWidgetItem(accountText(ace.account)));
        table->setItem(row, 2, new QTableWidgetItem(fmt::qs(ace.access)));
        table->setItem(row, 3, new QTableWidgetItem(fmt::qs(ace.applies_to)));
        table->setItem(row, 4, new QTableWidgetItem(ace.inherited ? tr("Yes") : tr("No")));
    }
    table->setFixedHeight(table->horizontalHeader()->sizeHint().height() + table->verticalHeader()->length() +
                          2 * table->frameWidth());
    table->setVisible(!acl.entries.empty());
    showRights(card, acl);
}

void SecurityView::showRights(const AclCard& card, const logic::AclDetail& acl) {
    const QModelIndexList rows = card.table->selectionModel()->selectedRows();
    const int row = rows.isEmpty() ? -1 : rows.first().row();
    if (row < 0 || row >= static_cast<int>(acl.entries.size())) {
        card.rights->setText(tr("Select a row to see every right of its mask."));
        card.rights->setVisible(!acl.entries.empty());
        return;
    }
    const logic::AceDetail& ace = acl.entries[static_cast<size_t>(row)];
    card.rights->setText(tr("Rights: %1\nFlags: %2").arg(fmt::qs(ace.rights), fmt::qs(ace.flags)));
    card.rights->setVisible(true);
}
