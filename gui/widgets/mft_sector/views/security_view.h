#pragma once

#include <QWidget>

#include "logic/ntfs_models.h"

class QLabel;
class QTableWidget;
class QVBoxLayout;

// Owner and permissions of a file
class SecurityView : public QWidget {
    Q_OBJECT
public:
    explicit SecurityView(QWidget* parent = nullptr);
    void loadData(const logic::MFTEntrySummary& entry, const logic::SecurityDetail& detail);

signals:
    void backRequested();
    void bytesRequested();

private:
    struct AclCard {
        QLabel* note = nullptr;
        QTableWidget* table = nullptr;
        QLabel* rights = nullptr;
    };
    AclCard createAclCard(QVBoxLayout* layout, const QString& title);
    static void fillAcl(const AclCard& card, const logic::AclDetail& acl);
    static void showRights(const AclCard& card, const logic::AclDetail& acl);

    logic::SecurityDetail detail_;
    QLabel* title_;
    QLabel* subtitle_;
    QLabel* owner_;
    QLabel* group_;
    QLabel* source_;
    QLabel* security_id_;
    QLabel* control_;
    AclCard dacl_;
    AclCard sacl_;
};
