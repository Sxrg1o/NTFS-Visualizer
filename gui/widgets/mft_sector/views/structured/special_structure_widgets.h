#pragma once

#include <QFrame>
#include <QStringList>

#include <functional>

#include "logic/ntfs_models.h"

class QFormLayout;
class QPushButton;
class QTableWidget;

class CollapsibleBlock : public QFrame {
    Q_OBJECT
public:
    explicit CollapsibleBlock(const QString& identifier, QWidget* parent = nullptr);
    const QString& identifier() const { return identifier_; }
    void setHeaderText(const QString& title, uint64_t size);
    void addDetailRow(const QString& label, const QString& value);

signals:
    void hovered(bool entered, const QString& identifier);

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

    QFormLayout* content_layout_;

private:
    void updateHeader();

    QString identifier_;
    QString title_;
    QPushButton* header_btn_;
    QFrame* content_frame_;
};

class MFTHeaderWidget : public CollapsibleBlock {
    Q_OBJECT
public:
    explicit MFTHeaderWidget(const logic::MFTEntryLayout& layout, QWidget* parent = nullptr);
};

class AttributeLayoutWidget : public CollapsibleBlock {
    Q_OBJECT
public:
    AttributeLayoutWidget(const QString& identifier, const logic::AttributeLayout& attr, QWidget* parent = nullptr);

signals:
    void entryRequested(uint64_t entry_number);

private:
    void addSpecialPanel(const QString& button_text, const QString& title, const QStringList& headers,
                         const QList<QStringList>& rows, std::function<void(int)> on_double_click = {});
};

class SimpleBlockWidget : public QFrame {
    Q_OBJECT
public:
    SimpleBlockWidget(const QString& object_name, const QString& text, QWidget* parent = nullptr);
};
