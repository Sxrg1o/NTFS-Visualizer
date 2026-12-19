#include "widgets/dir_tab/dir_entry_panel.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "theme/theme.h"
#include "utils/format.h"
#include "widgets/common/hex_view.h"
#include "widgets/fat/fat_chain_view.h"

namespace {

constexpr int CHAIN_MAX_HEIGHT = 130;
constexpr int ALL_SLOTS = -1;

QString kindText(const logic::DirEntrySummary& entry) {
    const QString kind = entry.is_volume_label ? QObject::tr("Volume label")
                         : entry.is_directory  ? QObject::tr("Directory")
                                               : QObject::tr("File");
    return entry.is_deleted ? QObject::tr("%1 (deleted)").arg(kind) : kind;
}

QString chainStats(const logic::FATChainInfo& chain) {
    const QString clusters = chain.n_clusters == 1 ? QObject::tr("1 cluster")
                                                   : QObject::tr("%1 clusters").arg(fmt::groupDigits(chain.n_clusters));
    const QString runs = chain.runs.size() == 1 ? QObject::tr("1 run")
                                                : QObject::tr("%1 runs").arg(fmt::groupDigits(chain.runs.size()));
    return QObject::tr("%1 in %2").arg(clusters, runs);
}

} // namespace

DirEntryPanel::DirEntryPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 0, 0, 0);
    layout->setSpacing(10);

    auto* header = new QLabel(tr("DIRECTORY ENTRY"), this);
    header->setObjectName("panelHeader");

    message_ = new QLabel(tr("Select an entry of the tree to see its fields, its bytes and its cluster chain."), this);
    message_->setObjectName("descriptionLabel");
    message_->setWordWrap(true);
    message_->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    card_ = new QFrame(this);
    card_->setObjectName("sectionCard");
    auto* card_layout = new QVBoxLayout(card_);
    card_layout->setSpacing(6);

    auto* title_row = new QHBoxLayout();
    title_ = new QLabel(card_);
    title_->setObjectName("sectionTitle");
    title_->setTextFormat(Qt::PlainText);
    title_->setWordWrap(true);
    title_->setIndent(0);
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    raw_button_ = new QPushButton(tr("View raw bytes"), card_);
    raw_button_->setToolTip(tr("Show the bytes of its first cluster"));
    connect(raw_button_, &QPushButton::clicked, this, [this] { 
        emit rawRequested(layout_.summary.first_cluster); });
    title_row->addWidget(title_, 1);
    title_row->addWidget(raw_button_, 0, Qt::AlignTop);

    kind_ = new QLabel(card_);
    kind_->setObjectName("valueLabel");
    kind_->setTextFormat(Qt::PlainText);
    kind_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    stats_ = new QLabel(card_);
    end_ = new QLabel(card_);
    end_->setWordWrap(true);

    card_layout->addLayout(title_row);
    card_layout->addWidget(kind_);
    card_layout->addWidget(stats_);
    card_layout->addWidget(end_);

    chain_view_ = new FATChainView();
    chain_scroll_ = new QScrollArea(this);
    chain_scroll_->setObjectName("clusterScrollArea");
    chain_scroll_->setWidgetResizable(true);
    chain_scroll_->setFrameShape(QFrame::NoFrame);
    chain_scroll_->setWidget(chain_view_);
    connect(chain_view_, &FATChainView::clusterActivated, this, &DirEntryPanel::rawRequested);

    slots_row_ = new QWidget();
    slots_layout_ = new QHBoxLayout(slots_row_);
    slots_layout_->setContentsMargins(0, 0, 0, 0);
    slots_layout_->setSpacing(6);
    slots_layout_->setSizeConstraint(QLayout::SetFixedSize);
    slots_scroll_ = new QScrollArea(this);
    slots_scroll_->setObjectName("clusterScrollArea");
    slots_scroll_->setFrameShape(QFrame::NoFrame);
    slots_scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    slots_scroll_->setWidget(slots_row_);
    slots_group_ = new QButtonGroup(this);
    connect(slots_group_, &QButtonGroup::idClicked, this, [this](int id) { showSlot(id - 1); });

    fields_table_ = createFieldsTable();
    hex_view_ = new HexView(this);

    layout->addWidget(header);
    layout->addWidget(message_);
    layout->addWidget(card_);
    layout->addWidget(chain_scroll_);
    layout->addWidget(slots_scroll_);
    layout->addWidget(fields_table_, 3);
    layout->addWidget(hex_view_, 2);
    layout->addStretch();

    connect(&Theme::instance(), &Theme::changed, this, &DirEntryPanel::applyEndColor);
    clearDetails();
}

QTableWidget* DirEntryPanel::createFieldsTable() {
    auto* table = new QTableWidget(this);
    table->setObjectName("structuredTableView");
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({tr("Description"), tr("Value"), tr("Bytes")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 12);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    connect(table, &QTableWidget::itemSelectionChanged, this, &DirEntryPanel::onFieldSelected);
    return table;
}

void DirEntryPanel::showLayout(const logic::DirEntryLayout& layout) {
    layout_ = layout;
    const logic::DirEntrySummary& entry = layout_.summary;
    const logic::FATChainInfo& chain = layout_.chain;

    title_->setText(fmt::qs(entry.name));
    title_->setToolTip(fmt::qs(entry.name).toHtmlEscaped());
    kind_->setText(QStringLiteral("%1  ·  %2").arg(fmt::qs(layout_.short_name), kindText(entry)));
    QStringList stats;
    if (!entry.is_directory && !entry.is_volume_label) stats << tr("%1 bytes").arg(fmt::groupDigits(entry.size));
    if (!chain.runs.empty()) stats << chainStats(chain);
    stats_->setText(stats.join(QStringLiteral("  ·  ")));
    end_->setText(fmt::qs(chain.end));
    applyEndColor();

    chain_view_->setChain(chain);
    updateSlotButtons();
    showSlot(static_cast<int>(layout_.disk_slots.size()) - 1);

    setDetailsVisible(true);
    raw_button_->setVisible(entry.first_cluster >= 2);
    stats_->setVisible(!stats.isEmpty());
    chain_scroll_->setVisible(!chain.runs.empty());
    slots_scroll_->setVisible(layout_.disk_slots.size() > 1);
    fitScrollHeights();
    QTimer::singleShot(0, this, [this] {
        if (auto* button = slots_group_->checkedButton()) slots_scroll_->ensureWidgetVisible(button, 0, 0);
    });
}

void DirEntryPanel::updateSlotButtons() {
    for (QAbstractButton* button : slots_group_->buttons()) delete button;
    if (layout_.disk_slots.size() < 2) return;

    const auto add = [this](const QString& text, const QString& tooltip, int slot) {
        auto* button = new QPushButton(QString(text).replace('&', "&&"), slots_row_);
        button->setCheckable(true);
        button->setToolTip(tooltip);
        slots_group_->addButton(button, slot + 1);
        slots_layout_->addWidget(button);
        button->show();
    };
    add(tr("All on disk"), tr("Every entry of this file, in disk order"), ALL_SLOTS);
    for (int i = 0; i < static_cast<int>(layout_.disk_slots.size()); i++) {
        const logic::DirSlot& slot = layout_.disk_slots[static_cast<size_t>(i)];
        const bool is_short = i + 1 == static_cast<int>(layout_.disk_slots.size());
        add(QStringLiteral("%1 · %2").arg(fmt::qs(slot.name), fmt::qs(slot.text)),
            is_short ? tr("The entry of the file: attributes, dates, first cluster and size")
                     : tr("Part of the long name (stored in reverse order)"), i);
    }
    slots_group_->button(static_cast<int>(layout_.disk_slots.size()))->setChecked(true);
}

const logic::DirSlot& DirEntryPanel::currentSlot() const {
    return slot_ == ALL_SLOTS ? layout_.all : layout_.disk_slots[static_cast<size_t>(slot_)];
}

void DirEntryPanel::showSlot(int slot) {
    slot_ = slot;
    const logic::DirSlot& current = currentSlot();
    {
        QSignalBlocker blocker(fields_table_);
        fields_table_->clearSelection();
        fields_table_->setRowCount(static_cast<int>(current.fields.size()));
        for (int row = 0; row < fields_table_->rowCount(); row++) {
            const auto& field = current.fields[static_cast<size_t>(row)];
            const QString range = field.size == 1 ? QString::number(field.offset)
                                                  : QStringLiteral("%1-%2").arg(field.offset).arg(field.offset + field.size - 1);
            fields_table_->setItem(row, 0, new QTableWidgetItem(fmt::qs(field.description)));
            fields_table_->setItem(row, 1, new QTableWidgetItem(fmt::qs(field.value)));
            fields_table_->setItem(row, 2, new QTableWidgetItem(range));
        }
        fields_table_->scrollToTop();
    }
    const QByteArray raw(reinterpret_cast<const char*>(current.raw_bytes.data()), static_cast<qsizetype>(current.raw_bytes.size()));
    hex_view_->setData(raw, makeColorRanges(current.fields,
        [](const logic::BootSectorField& f) { return f.offset; },
        [](const logic::BootSectorField& f) { return f.size; }));
}

void DirEntryPanel::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    fitScrollHeights();
}

void DirEntryPanel::fitScrollHeights() {
    const int width = contentsRect().width() - layout()->contentsMargins().left();
    chain_scroll_->setFixedHeight(std::min(chain_view_->heightForWidth(width), CHAIN_MAX_HEIGHT));
    slots_layout_->activate();
    const QSize row = slots_layout_->sizeHint();
    const bool overflows = row.width() > width;
    slots_scroll_->setHorizontalScrollBarPolicy(overflows ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
    slots_scroll_->setFixedHeight(row.height() + (overflows ? slots_scroll_->horizontalScrollBar()->sizeHint().height() : 0));
}

void DirEntryPanel::clearDetails() {
    layout_ = {};
    slot_ = ALL_SLOTS;
    chain_view_->clear();
    setDetailsVisible(false);
}

void DirEntryPanel::setDetailsVisible(bool visible) {
    message_->setVisible(!visible);
    card_->setVisible(visible);
    chain_scroll_->setVisible(visible);
    slots_scroll_->setVisible(visible);
    fields_table_->setVisible(visible);
    hex_view_->setVisible(visible);
}

void DirEntryPanel::onFieldSelected() {
    const auto rows = fields_table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) return;
    const auto& field = currentSlot().fields[static_cast<size_t>(rows.first().row())];
    hex_view_->highlightRange(field.offset, field.size);
}

void DirEntryPanel::applyEndColor() {
    const Theme::Colors& theme = Theme::colors();
    const bool warn = layout_.chain.broken || layout_.summary.is_deleted;
    end_->setStyleSheet(QStringLiteral("color: %1;").arg((warn ? theme.red : theme.muted).name()));
}
