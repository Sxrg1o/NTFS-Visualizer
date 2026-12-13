#pragma once

#include <QFrame>
#include <QWidget>

#include "logic/ntfs_models.h"
#include "widgets/common/hex_view.h"

class QGridLayout;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QVBoxLayout;

class StructuredAttributeView : public QFrame {
    Q_OBJECT
public:
    explicit StructuredAttributeView(QWidget* parent = nullptr);
    // Returns true when a structured (field by field) view is available
    bool updateView(const logic::MFTEntrySummary& entry, const logic::AttributeDetail& detail);
    void clearView();

signals:
    void fieldSelected(uint64_t offset, uint64_t size);

private:
    QGridLayout* createSectionCard(const QString& title);
    void buildMainHeader(const logic::MFTEntrySummary& entry, const logic::AttributeSummary& summary);
    void buildAttributeHeader(const logic::AttributeSummary& summary);
    void renderContent(const std::vector<logic::AttributeField>& fields);

    QVBoxLayout* layout_;
    std::vector<logic::AttributeField> fields_;
};

class AttributeView : public QWidget {
    Q_OBJECT
public:
    explicit AttributeView(QWidget* parent = nullptr);
    void loadData(const logic::MFTEntrySummary& entry, const logic::AttributeDetail& detail, HexView::Fetcher fetcher);

signals:
    void backRequested();

private slots:
    void toggleView();
    void onFieldSelected(uint64_t offset, uint64_t size);

private:
    QPushButton* toggle_button_;
    QStackedWidget* stack_;
    StructuredAttributeView* structured_view_;
    HexView* hex_view_;
};
