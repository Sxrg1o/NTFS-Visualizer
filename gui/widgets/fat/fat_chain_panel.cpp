#include "widgets/fat/fat_chain_panel.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "theme/theme.h"
#include "utils/format.h"
#include "widgets/fat/fat_chain_view.h"
#include "widgets/fat/fat_entry_text.h"

FATChainPanel::FATChainPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 0, 10, 0);
    layout->setSpacing(10);

    auto* header = new QLabel(tr("CLUSTER CHAIN"), this);
    header->setObjectName("panelHeader");

    message_ = new QLabel(this);
    message_->setObjectName("descriptionLabel");
    message_->setWordWrap(true);
    message_->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    card_ = new QFrame(this);
    card_->setObjectName("sectionCard");
    auto* card_layout = new QVBoxLayout(card_);
    card_layout->setSpacing(6);

    auto* title_row = new QHBoxLayout();
    title_ = new QLabel(card_);
    title_->setObjectName("sectionTitle");
    raw_button_ = new QPushButton(tr("View raw bytes"), card_);
    raw_button_->setToolTip(tr("Show the bytes of this cluster in the data area"));
    connect(raw_button_, &QPushButton::clicked, this, [this] { emit rawRequested(cluster_); });
    title_row->addWidget(title_);
    title_row->addStretch();
    title_row->addWidget(raw_button_, 0, Qt::AlignTop);

    entry_ = new QLabel(card_);
    entry_->setObjectName("valueLabel");
    entry_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    other_ = new QLabel(card_);
    other_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    stats_ = new QLabel(card_);
    end_ = new QLabel(card_);
    end_->setWordWrap(true);

    card_layout->addLayout(title_row);
    card_layout->addWidget(entry_);
    card_layout->addWidget(other_);
    card_layout->addWidget(stats_);
    card_layout->addWidget(end_);

    view_ = new FATChainView();
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName("clusterScrollArea");
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidget(view_);
    connect(view_, &FATChainView::clusterClicked, this, &FATChainPanel::clusterRequested);
    connect(view_, &FATChainView::clusterActivated, this, &FATChainPanel::rawRequested);

    hint_ = new QLabel(tr("Click a cluster to find it in the table, double-click it to see its bytes."), this);
    hint_->setObjectName("descriptionLabel");
    hint_->setWordWrap(true);

    layout->addWidget(header);
    layout->addWidget(message_);
    layout->addWidget(card_);
    layout->addWidget(hint_);
    layout->addWidget(scroll_, 1);
    layout->addStretch();

    connect(&Theme::instance(), &Theme::changed, this, &FATChainPanel::applyEndColor);
    clearDetails();
}

void FATChainPanel::showLayout(const logic::FATEntryLayout& layout) {
    const logic::FATChainInfo& chain = layout.chain;
    cluster_ = layout.cluster;

    message_->hide();
    card_->show();
    title_->setText(tr("Cluster %1").arg(layout.cluster));
    entry_->setText(tr("FAT entry %1  ·  %2")
                        .arg(fatRawText(layout.entry.raw, hex_digits_), fatEntryText(layout.entry.type, layout.entry.raw)));

    other_->setVisible(layout.other.has_value());
    if (layout.other) {
        other_->setText(tr("In FAT %1: %2  ·  %3").arg(other_fat_)
                            .arg(fatRawText(layout.other->raw, hex_digits_), fatEntryText(layout.other->type, layout.other->raw)));
    }

    const bool no_chain = layout.entry.type == fat::EntryType::Free || layout.entry.type == fat::EntryType::Bad;
    if (no_chain) {
        stats_->setText(layout.entry.type == fat::EntryType::Free
                            ? tr("This cluster is free: it belongs to no file.")
                            : tr("This cluster is marked as bad: it is never allocated."));
        end_->hide();
        view_->clear();
        scroll_->hide();
        hint_->hide();
        return;
    }

    const QString clusters = chain.n_clusters == 1 ? tr("1 cluster") : tr("%1 clusters").arg(fmt::groupDigits(chain.n_clusters));
    const QString runs = chain.runs.size() == 1 ? tr("1 run") : tr("%1 runs").arg(fmt::groupDigits(chain.runs.size()));
    stats_->setText(tr("%1 in %2").arg(clusters, runs));
    end_->setText(fmt::qs(chain.end));
    broken_ = chain.broken;
    applyEndColor();
    end_->show();

    view_->setChain(chain);
    scroll_->show();
    hint_->show();
}

void FATChainPanel::clearDetails() {
    message_->setText(tr("Select an entry of the table to see the chain of clusters that continues from it."));
    message_->show();
    card_->hide();
    view_->clear();
    scroll_->hide();
    hint_->hide();
}

void FATChainPanel::applyEndColor() {
    const Theme::Colors& theme = Theme::colors();
    end_->setStyleSheet(QStringLiteral("color: %1;").arg((broken_ ? theme.red : theme.muted).name()));
}
