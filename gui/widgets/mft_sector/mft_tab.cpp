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
#include "widgets/mft_sector/views/security_view.h"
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
    security_view_ = new SecurityView(this);

    stack_->addWidget(main_view_);
    stack_->addWidget(structured_view_);
    stack_->addWidget(attribute_view_);
    stack_->addWidget(index_view_);
    stack_->addWidget(security_view_);
    layout->addWidget(stack_);

    // Signals are wired between the children directly: they die with this tab
    connect(entries_panel_, &MFTEntriesPanel::entrySelected, attributes_panel_, &MFTAttributesPanel::displayForEntry);
    connect(entries_panel_, &MFTEntriesPanel::selectionCleared, attributes_panel_, &MFTAttributesPanel::clearDetails);
    connect(attributes_panel_, &MFTAttributesPanel::attributeRequested, this, &MFTTab::showAttributeDetail);
    connect(attributes_panel_, &MFTAttributesPanel::structureRequested, this, &MFTTab::showEntryStructure);
    connect(attributes_panel_, &MFTAttributesPanel::indexTreeRequested, this, &MFTTab::showIndexTree);
    connect(attributes_panel_, &MFTAttributesPanel::securityRequested, this, &MFTTab::showSecurity);
    connect(structured_view_, &SplitMFTView::backRequested, this, &MFTTab::goBack);
    connect(attribute_view_, &AttributeView::backRequested, this, &MFTTab::goBack);
    connect(index_view_, &IndexTreeView::backRequested, this, &MFTTab::goBack);
    connect(security_view_, &SecurityView::backRequested, this, &MFTTab::goBack);
    connect(security_view_, &SecurityView::bytesRequested, this, &MFTTab::showSecurityBytes);
    connect(index_view_, &IndexTreeView::securityEntryRequested, this, &MFTTab::showSdsEntry);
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
    showView(attribute_view_);
}

void MFTTab::showEntryStructure(const logic::MFTEntrySummary& entry) {
    const auto layout = logic_->mft_entry_layout(entry.entry_number);
    if (!layout) {
        QMessageBox::warning(this, tr("MFT Entry"), tr("Entry %1 could not be read.").arg(entry.entry_number));
        return;
    }
    structured_view_->loadData(entry, *layout);
    showView(structured_view_);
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
    showView(index_view_);
}

void MFTTab::showSecurity(const logic::MFTEntrySummary& entry) {
    const auto detail = logic_->security_detail(entry.entry_number);
    if (!detail) {
        QMessageBox::information(this, tr("Security"),
            tr("Entry %1 has no security descriptor: its security ID is 0 and it has no "
               "$SECURITY_DESCRIPTOR attribute.").arg(entry.entry_number));
        return;
    }
    security_entry_ = entry;
    security_id_ = detail->security_id;
    security_view_->loadData(entry, *detail);
    showView(security_view_);
}

void MFTTab::showSecurityBytes() {
    if (!security_entry_) return;
    if (security_id_ != 0 && logic_->sds_entry_detail(security_id_)) {
        showSdsEntry(security_id_);
        return;
    }
    for (const logic::AttributeSummary& attr : security_entry_->attributes) {
        if (attr.type_code == ntfs::ATTR_SECURITY_DESC) {
            showAttributeDetail(*security_entry_, attr);
            return;
        }
    }
}

void MFTTab::showSdsEntry(uint32_t security_id) {
    const auto detail = logic_->sds_entry_detail(security_id);
    const auto secure = logic_->mft_entry_summary(ntfs::MDF_SECURE);
    if (!detail || !secure) {
        QMessageBox::warning(this, tr("$SDS"), tr("The descriptor %1 is not in $Secure:$SDS.").arg(security_id));
        return;
    }
    std::weak_ptr<logic::NtfsHandler> weak = logic_;
    const logic::AttributeSummary attr = detail->summary;
    auto fetcher = [weak, attr](uint64_t offset, uint64_t size) {
        auto handler = weak.lock();
        if (!handler) return QByteArray();
        const auto bytes = handler->raw_attribute_bytes(attr.mft_entry, attr.type_code, attr.attr_id, offset, size);
        return QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size()));
    };
    attribute_view_->loadData(*secure, *detail, fetcher);
    showView(attribute_view_);
}

void MFTTab::showView(QWidget* view) {
    QWidget* current = stack_->currentWidget();
    if (current == view) return;
    if (current != main_view_) history_.push_back(current);
    else history_.clear();
    stack_->setCurrentWidget(view);
}

void MFTTab::goBack() {
    if (history_.empty()) {
        showMainView();
        return;
    }
    QWidget* previous = history_.back();
    history_.pop_back();
    stack_->setCurrentWidget(previous);
}

void MFTTab::showMainView() {
    history_.clear();
    stack_->setCurrentWidget(main_view_);
}
