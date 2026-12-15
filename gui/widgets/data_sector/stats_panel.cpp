#include "widgets/data_sector/stats_panel.h"

#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>

#include "utils/format.h"

StatisticsPanel::StatisticsPanel(QWidget* parent) : QWidget(parent) {
    setObjectName("statsPanel");
    setFixedWidth(300);

    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(15, 15, 15, 15);
    main_layout->setSpacing(20);

    auto add_section = [&](const QString& title, const QList<QPair<QString, QString>>& rows) {
        auto* header = new QLabel(title, this);
        header->setObjectName("statsHeader");
        main_layout->addWidget(header);
        auto* frame = new QFrame(this);
        auto* form = new QFormLayout(frame);
        form->setRowWrapPolicy(QFormLayout::WrapAllRows);
        form->setLabelAlignment(Qt::AlignLeft);
        for (const auto& [key, text] : rows) {
            auto* value = new QLabel("N/A", frame);
            labels_[key] = value;
            form->addRow(text, value);
        }
        main_layout->addWidget(frame);
    };

    add_section(tr("DATA AREA STATISTICS"), {
        {"total_clusters", tr("Total Clusters:")},
        {"used_volume", tr("Used (volume):")},
        {"free_volume", tr("Free (volume):")},
        {"bad_volume", tr("Bad (volume):")},
        {"used_page", tr("Used (page):")},
        {"free_page", tr("Free (page):")},
        {"bad_page", tr("Bad (page):")},
    });
    add_section(tr("CLUSTER INFORMATION"), {
        {"cluster_size", tr("Cluster Size:")},
        {"total_size", tr("Total Size:")},
        {"used_space", tr("Used Space (volume):")},
        {"free_space", tr("Free Space (volume):")},
        {"page_range", tr("Clusters in this page:")},
    });
    main_layout->addStretch();
}

void StatisticsPanel::updateStats(const logic::DataAreaInfo& info, const logic::ClusterChunk* page) {
    auto percent = [&](uint64_t part) {
        if (info.total_clusters == 0) return QString();
        return QStringLiteral(" (%1%)").arg(100.0 * static_cast<double>(part) / static_cast<double>(info.total_clusters), 0, 'f', 1);
    };
    labels_["total_clusters"]->setText(fmt::groupDigits(info.total_clusters));
    labels_["used_volume"]->setText(fmt::groupDigits(info.used_clusters) + percent(info.used_clusters));
    labels_["free_volume"]->setText(fmt::groupDigits(info.free_clusters) + percent(info.free_clusters));
    labels_["bad_volume"]->setText(fmt::groupDigits(info.bad_clusters));
    labels_["cluster_size"]->setText(fmt::formatBytes(info.cluster_size_bytes));
    labels_["total_size"]->setText(fmt::formatBytes(info.total_size_bytes));
    labels_["used_space"]->setText(fmt::formatBytes(info.used_clusters * info.cluster_size_bytes));
    labels_["free_space"]->setText(fmt::formatBytes(info.free_clusters * info.cluster_size_bytes));

    if (page) {
        labels_["used_page"]->setText(fmt::groupDigits(page->used_clusters));
        labels_["free_page"]->setText(fmt::groupDigits(page->free_clusters));
        labels_["bad_page"]->setText(fmt::groupDigits(page->bad_clusters));
        const uint64_t last = page->start_cluster_index + page->statuses.size();
        labels_["page_range"]->setText(page->statuses.empty() ? QStringLiteral("-")
            : QStringLiteral("%1 - %2").arg(fmt::groupDigits(page->start_cluster_index), fmt::groupDigits(last - 1)));
    } else {
        for (const char* key : {"used_page", "free_page", "bad_page", "page_range"}) labels_[key]->setText("N/A");
    }
}
