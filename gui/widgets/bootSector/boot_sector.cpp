#include "widgets/bootSector/boot_sector.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHeaderView>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include "logic/ntfs_handler.h"
#include "utils/format.h"
#include "widgets/common/hex_view.h"

BootSectorTab::BootSectorTab(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* main_layout = new QHBoxLayout(this);
    main_layout->setContentsMargins(20, 20, 20, 20);
    main_layout->setSpacing(20);

    view_stack_ = new QStackedWidget(this);
    structured_table_ = createStructuredTable();
    hex_view_ = new HexView(this);
    view_stack_->addWidget(structured_table_);
    view_stack_->addWidget(hex_view_);
    main_layout->addWidget(view_stack_, 1);

    auto* control_panel = new QWidget(this);
    control_panel->setFixedWidth(100);
    auto* control_layout = new QVBoxLayout(control_panel);
    control_layout->setContentsMargins(0, 0, 0, 0);

    auto* group = new QButtonGroup(this);
    group->setExclusive(true);
    auto* button_structured = new QPushButton(tr("Structured"), control_panel);
    button_structured->setCheckable(true);
    button_structured->setChecked(true);
    button_structured->setObjectName("segmentedButtonTop");
    button_raw_ = new QPushButton(tr("Hex View"), control_panel);
    button_raw_->setCheckable(true);
    button_raw_->setObjectName("segmentedButtonBottom");
    group->addButton(button_structured, 0);
    group->addButton(button_raw_, 1);
    connect(group, &QButtonGroup::idClicked, view_stack_, &QStackedWidget::setCurrentIndex);

    auto* container = new QFrame(control_panel);
    container->setObjectName("segmentedButtonContainer");
    auto* container_layout = new QVBoxLayout(container);
    container_layout->setContentsMargins(0, 0, 0, 0);
    container_layout->setSpacing(0);
    container_layout->addWidget(button_structured);
    container_layout->addWidget(button_raw_);
    control_layout->addWidget(container);
    control_layout->addStretch();
    main_layout->addWidget(control_panel);

    loadInitialData();
}

QTableWidget* BootSectorTab::createStructuredTable() {
    auto* table = new QTableWidget(this);
    table->setObjectName("structuredTableView");
    QFont font = table->font();
    font.setPointSize(12);
    table->setFont(font);
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({tr("Description"), tr("Value"), tr("Bytes")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(QFontMetrics(font).height() + 12);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    connect(table, &QTableWidget::itemSelectionChanged, this, &BootSectorTab::onSelectionChanged);
    return table;
}

void BootSectorTab::loadInitialData() {
    info_ = logic_->boot_sector_info();
    structured_table_->setRowCount(static_cast<int>(info_.fields.size()));
    for (int row = 0; row < static_cast<int>(info_.fields.size()); row++) {
        const auto& field = info_.fields[static_cast<size_t>(row)];
        structured_table_->setItem(row, 0, new QTableWidgetItem(fmt::qs(field.description)));
        structured_table_->setItem(row, 1, new QTableWidgetItem(fmt::qs(field.value)));
        const QString range = field.size == 1 ? QString::number(field.offset)
                                              : QStringLiteral("%1-%2").arg(field.offset).arg(field.offset + field.size - 1);
        structured_table_->setItem(row, 2, new QTableWidgetItem(range));
    }

    const QByteArray raw(reinterpret_cast<const char*>(info_.raw_bytes.data()), static_cast<qsizetype>(info_.raw_bytes.size()));
    hex_view_->setData(raw, makeColorRanges(info_.fields,
        [](const logic::BootSectorField& f) { return f.offset; },
        [](const logic::BootSectorField& f) { return f.size; }));
}

void BootSectorTab::onSelectionChanged() {
    const auto selected = structured_table_->selectedItems();
    if (selected.isEmpty()) return;
    const int row = selected.first()->row();
    if (row < 0 || row >= static_cast<int>(info_.fields.size())) return;

    view_stack_->setCurrentWidget(hex_view_);
    button_raw_->setChecked(true);
    const auto& field = info_.fields[static_cast<size_t>(row)];
    hex_view_->highlightRange(field.offset, field.size);
}
