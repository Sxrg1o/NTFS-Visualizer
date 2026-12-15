#include "widgets/data_sector/data_area.h"

#include "theme/theme.h"

#include <QDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

#include "logic/fs_handler.h"
#include "utils/format.h"
#include "widgets/common/hex_view.h"
#include "widgets/common/pagination.h"
#include "widgets/data_sector/cluster_map.h"
#include "widgets/data_sector/stats_panel.h"

DataAreaTab::DataAreaTab(std::shared_ptr<logic::FsHandler> handler, QWidget* parent)
    : QWidget(parent), logic_(std::move(handler)) {
    auto* main_layout = new QHBoxLayout(this);
    auto* left = new QVBoxLayout();
    left->setSpacing(15);

    pagination_ = new PaginationControls(true, this);
    pagination_->setInputPlaceholder(tr("Page"));
    left->addWidget(pagination_);
    left->addWidget(createLegend());

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setObjectName("clusterScrollArea");
    cluster_map_ = new ClusterMapView();
    scroll->setWidget(cluster_map_);
    left->addWidget(scroll, 1);

    status_bar_ = new QLabel(tr("Hover over a cluster for details, click to see its content"), this);
    status_bar_->setObjectName("statusBar");
    left->addWidget(status_bar_);
    main_layout->addLayout(left, 1);

    stats_panel_ = new StatisticsPanel(this);
    main_layout->addWidget(stats_panel_);

    connect(pagination_, &PaginationControls::firstClicked, this, [this] { goToPage(0); });
    connect(pagination_, &PaginationControls::prevClicked, this, [this] { goToPage(current_page_ - 1); });
    connect(pagination_, &PaginationControls::nextClicked, this, [this] { goToPage(current_page_ + 1); });
    connect(pagination_, &PaginationControls::lastClicked, this, [this] { goToPage(total_pages_ - 1); });
    connect(pagination_, &PaginationControls::inputSubmitted, this, [this](const QString& text) {
        bool ok = false;
        const int64_t page = text.toLongLong(&ok) - 1;
        if (ok && page >= 0 && page < total_pages_) goToPage(page);
        else pagination_->setInputText(QString::number(current_page_ + 1));
    });
    connect(cluster_map_, &ClusterMapView::clusterClicked, this, &DataAreaTab::showClusterDetail);
    connect(cluster_map_, &ClusterMapView::clusterHovered, this, [this](uint64_t cluster) {
        status_bar_->setText(tr("Cluster: %1  (byte offset %2)").arg(fmt::groupDigits(cluster),
                             fmt::groupDigits(logic_->cluster_byte_offset(cluster))));
    });
}

void DataAreaTab::loadInitialData() {
    info_ = logic_->data_area_info();
    total_pages_ = static_cast<int64_t>(std::max<uint64_t>(info_.total_pages, 1));
    pagination_->setInfoText(tr("/ %1").arg(fmt::groupDigits(static_cast<uint64_t>(total_pages_))));
    stats_panel_->updateStats(info_);
    goToPage(0);
}

void DataAreaTab::goToPage(int64_t page) {
    if (page < 0 || page >= total_pages_) return;
    current_page_ = page;
    pagination_->setInputText(QString::number(page + 1));
    const bool not_first = page > 0;
    const bool not_last = page < total_pages_ - 1;
    pagination_->setButtonsEnabled(not_first, not_first, not_last, not_last);

    const logic::ClusterChunk chunk = logic_->cluster_chunk(static_cast<uint64_t>(page));
    stats_panel_->updateStats(info_, &chunk);
    cluster_map_->displayChunk(chunk.start_cluster_index, chunk.statuses);
}

void DataAreaTab::showClusterDetail(uint64_t cluster) {
    const std::vector<uint8_t> bytes = logic_->raw_cluster_bytes(cluster);

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Cluster #%1 - Raw Data").arg(fmt::groupDigits(cluster)));
    dialog.setMinimumSize(800, 600);
    auto* layout = new QVBoxLayout(&dialog);
    const uint64_t offset = logic_->cluster_byte_offset(cluster);
    auto* info = new QLabel(tr("Byte offset in the volume: %1 (0x%2)")
                                .arg(fmt::groupDigits(offset))
                                .arg(offset, 0, 16), &dialog);
    auto* hex_view = new HexView(&dialog);
    hex_view->setData(QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size())));
    layout->addWidget(info);
    layout->addWidget(hex_view);
    dialog.exec();
}

QWidget* DataAreaTab::createLegend() {
    auto* container = new QWidget(this);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(5, 0, 5, 0);
    layout->setSpacing(15);
    layout->setAlignment(Qt::AlignCenter);

    const QList<QPair<QString, ClusterStatus::Type>> items = {
        {tr("Used"), ClusterStatus::USED}, {tr("Free"), ClusterStatus::FREE}, {tr("Bad"), ClusterStatus::BAD}};
    for (const auto& [name, status] : items) {
        auto* box = new QFrame(container);
        box->setFixedSize(14, 14);
        auto paint_box = [box, status = status] {
            box->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 3px;").arg(ClusterMapView::statusColor(status).name()));
        };
        paint_box();
        connect(&Theme::instance(), &Theme::changed, box, paint_box);
        layout->addWidget(box);
        layout->addWidget(new QLabel(name, container));
    }
    return container;
}
