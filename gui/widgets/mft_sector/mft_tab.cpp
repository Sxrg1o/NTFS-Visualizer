#include "widgets/mft_sector/mft_tab.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QSplitter>
#include <QStackedWidget>

#include "logic/ntfs_handler.h"
#include "widgets/mft_sector/mft_attributes_panel.h"
#include "widgets/mft_sector/mft_entries_panel.h"
#include "widgets/mft_sector/views/attribute_view.h"
#include "widgets/mft_sector/views/index/index_view.h"
#include "widgets/mft_sector/views/structured/structured_view.h"

MFTTab::MFTTab(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* layout = new QHBoxLayout(this);
    stack_ = new QStackedWidget(this);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    entries_panel_ = new MFTEntriesPanel(logic_, splitter);
    attributes_panel_ = new MFTAttributesPanel(splitter);
    splitter->addWidget(entries_panel_);
    splitter->addWidget(attributes_panel_);
    splitter->setSizes({600, 400});
    main_view_ = splitter;

    structured_view_ = new SplitMFTView(this);
    attribute_view_ = new AttributeView(this);
    index_view_ = new IndexTreeView(this);

    stack_->addWidget(main_view_);
    stack_->addWidget(structured_view_);
    stack_->addWidget(attribute_view_);
    stack_->addWidget(index_view_);
    layout->addWidget(stack_);

    // Signals are wired between the children directly: they die with this tab
    connect(entries_panel_, &MFTEntriesPanel::entrySelected, attributes_panel_, &MFTAttributesPanel::displayForEntry);
    connect(entries_panel_, &MFTEntriesPanel::selectionCleared, attributes_panel_, &MFTAttributesPanel::clearDetails);
    connect(attributes_panel_, &MFTAttributesPanel::attributeRequested, this, &MFTTab::showAttributeDetail);
    connect(attributes_panel_, &MFTAttributesPanel::structureRequested, this, &MFTTab::showEntryStructure);
    connect(attributes_panel_, &MFTAttributesPanel::indexTreeRequested, this, &MFTTab::showIndexTree);
    connect(structured_view_, &SplitMFTView::backRequested, this, &MFTTab::showMainView);
    connect(attribute_view_, &AttributeView::backRequested, this, &MFTTab::showMainView);
    connect(index_view_, &IndexTreeView::backRequested, this, &MFTTab::showMainView);
    connect(structured_view_, &SplitMFTView::entryRequested, this, [this](uint64_t entry) {
        showMainView();
        entries_panel_->goToEntry(entry);
    });
    connect(index_view_, &IndexTreeView::entryRequested, this, [this](uint64_t entry) {
        showMainView();
        entries_panel_->goToEntry(entry);
    });

    entries_panel_->loadInitialData();
}

void MFTTab::showAttributeDetail(const logic::MFTEntrySummary& entry, const logic::AttributeSummary& attr) {
    const logic::AttributeDetail detail = logic_->parsed_attribute_detail(entry.entry_number, attr);
    std::weak_ptr<logic::NtfsHandler> weak = logic_;
    auto fetcher = [weak, attr](uint64_t offset, uint64_t size) {
        auto handler = weak.lock();
        if (!handler) return QByteArray();
        const auto bytes = handler->raw_attribute_bytes(attr.mft_entry, attr.type_code, attr.attr_id, offset, size);
        return QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size()));
    };
    attribute_view_->loadData(entry, detail, fetcher);
    stack_->setCurrentWidget(attribute_view_);
}

void MFTTab::showEntryStructure(const logic::MFTEntrySummary& entry) {
    const auto layout = logic_->mft_entry_layout(entry.entry_number);
    if (!layout) {
        QMessageBox::warning(this, tr("MFT Entry"), tr("Entry %1 could not be read.").arg(entry.entry_number));
        return;
    }
    structured_view_->loadData(entry, *layout);
    stack_->setCurrentWidget(structured_view_);
}

void MFTTab::showIndexTree(const logic::MFTEntrySummary& entry, const QString& index_name) {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::shared_ptr<logic::IndexTreeDisplayNode> tree = logic_->index_tree(entry.entry_number, index_name.toStdString());
    QApplication::restoreOverrideCursor();
    if (!tree) {
        QMessageBox::warning(this, tr("Index"), tr("The index '%1' could not be loaded.").arg(index_name));
        return;
    }
    index_view_->loadData(entry, tree);
    stack_->setCurrentWidget(index_view_);
}

void MFTTab::showMainView() {
    stack_->setCurrentWidget(main_view_);
}
