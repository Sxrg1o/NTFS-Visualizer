#pragma once

#include <QWidget>

#include <memory>
#include <optional>
#include <vector>

#include "logic/ntfs_models.h"

namespace logic { class NtfsHandler; }
class AttributeView;
class IndexTreeView;
class MFTAttributesPanel;
class MFTEntriesPanel;
class QStackedWidget;
class SecurityView;
class SplitMFTView;

class MFTTab : public QWidget {
    Q_OBJECT
public:
    explicit MFTTab(std::shared_ptr<logic::NtfsHandler> handler, QWidget* parent = nullptr);

private slots:
    void showAttributeDetail(const logic::MFTEntrySummary& entry, const logic::AttributeSummary& attr);
    void showEntryStructure(const logic::MFTEntrySummary& entry);
    void showIndexTree(const logic::MFTEntrySummary& entry, const QString& index_name);
    void showSecurity(const logic::MFTEntrySummary& entry);
    void showSecurityBytes();
    void showSdsEntry(uint32_t security_id);
    void showMainView();
    void goBack();

private:
    void showView(QWidget* view);

    std::shared_ptr<logic::NtfsHandler> logic_;
    QStackedWidget* stack_;
    QWidget* main_view_;
    MFTEntriesPanel* entries_panel_;
    MFTAttributesPanel* attributes_panel_;
    SplitMFTView* structured_view_;
    AttributeView* attribute_view_;
    IndexTreeView* index_view_;
    SecurityView* security_view_;
    std::optional<logic::MFTEntrySummary> security_entry_;
    uint32_t security_id_ = 0;
    std::vector<QWidget*> history_;
};
