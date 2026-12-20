#pragma once

#include <QWidget>

#include <optional>

#include "logic/ntfs_models.h"

class QLabel;
class QPushButton;
class QVBoxLayout;

class MFTAttributesPanel : public QWidget {
    Q_OBJECT
public:
    explicit MFTAttributesPanel(QWidget* parent = nullptr);

public slots:
    void displayForEntry(const logic::MFTEntrySummary& entry);
    void clearDetails();

signals:
    void attributeRequested(const logic::MFTEntrySummary& entry, const logic::AttributeSummary& attr);
    void structureRequested(const logic::MFTEntrySummary& entry);
    void securityRequested(const logic::MFTEntrySummary& entry);
    void indexTreeRequested(const logic::MFTEntrySummary& entry, const QString& index_name);

private:
    QPushButton* createActionButton(const QString& text);
    static void clearLayout(QVBoxLayout* layout);

    std::optional<logic::MFTEntrySummary> current_;
    QLabel* title_;
    QVBoxLayout* attributes_layout_;
    QVBoxLayout* index_layout_;
    QPushButton* view_entry_btn_;
    QPushButton* security_btn_;
};
