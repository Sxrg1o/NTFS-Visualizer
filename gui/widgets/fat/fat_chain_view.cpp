#include "widgets/fat/fat_chain_view.h"

#include <QMetaMethod>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>

#include "theme/theme.h"
#include "utils/format.h"

namespace {

constexpr int PAD = 8;
constexpr int BOX_H = 30;
constexpr int ARROW_W = 30;
constexpr int LINE_GAP = 12;
constexpr double RADIUS = 5.0;
constexpr int FONT_PT = 9;
constexpr uint32_t MAX_BOXES = 6;
constexpr size_t MAX_RUNS = 500;

QColor runFill() { return Theme::mix(Theme::colors().surface, Theme::colors().accent, 0.25); }
QColor runBorder() { return Theme::mix(Theme::colors().surface, Theme::colors().accent, 0.6); }
QColor hoverFill() { return Theme::mix(Theme::colors().surface, Theme::colors().accent, 0.45); }

} // namespace

FATChainView::FATChainView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void FATChainView::setChain(const logic::FATChainInfo& chain) {
    chain_ = chain;
    current_ = chain.runs.empty() ? 0 : chain.runs.front().first;

    uint32_t biggest = 0;
    for (const logic::ClusterRun& run : chain.runs) biggest = std::max(biggest, run.last);
    const QFontMetrics mono(Theme::monoFont(FONT_PT));
    box_width_ = std::max(40, mono.horizontalAdvance(QString::number(biggest)) + 18);

    relayout();
    updateGeometry();
}

void FATChainView::clear() {
    chain_.reset();
    items_.clear();
    hovered_ = -1;
    setMinimumSize(0, 0);
    update();
}

QSize FATChainView::sizeHint() const {
    return QSize(320, std::max(minimumHeight(), BOX_H + 2 * PAD));
}

int FATChainView::heightForWidth(int width) const {
    int height = 0;
    buildItems(width, &height);
    return height;
}

std::vector<FATChainView::Item> FATChainView::buildItems(int width, int* height, int* min_width) const {
    std::vector<Item> items;
    if (height) *height = 0;
    if (min_width) *min_width = 0;
    if (!chain_) return items;

    const QFontMetrics mono(Theme::monoFont(FONT_PT));
    QFont bold = font();
    bold.setPointSize(FONT_PT);
    bold.setBold(true);
    const QFontMetrics text(bold);

    int x = PAD;
    int y = PAD;
    int widest = 0;
    auto place = [&](int group_width) {
        const bool arrow = !items.empty();
        const int need = (arrow ? ARROW_W : 0) + group_width;
        widest = std::max(widest, need);
        if (x > PAD && x + need > width - PAD) {
            x = PAD;
            y += BOX_H + LINE_GAP;
        }
        if (arrow) {
            Item a;
            a.kind = Kind::Arrow;
            a.rect = QRect(x, y, ARROW_W, BOX_H);
            items.push_back(a);
            x += ARROW_W;
        }
        const int start = x;
        x += group_width;
        return start;
    };

    const auto& runs = chain_->runs;
    const size_t shown = std::min(runs.size(), MAX_RUNS);
    for (size_t i = 0; i < shown; i++) {
        const logic::ClusterRun& run = runs[i];
        const uint32_t count = run.last - run.first + 1;
        std::vector<Item> group;
        auto add = [&](Kind kind, uint32_t cluster, uint32_t n, int w) {
            Item it;
            it.kind = kind;
            it.cluster = cluster;
            it.count = n;
            it.run = i;
            it.rect = QRect(0, 0, w, BOX_H);
            group.push_back(it);
        };
        if (count <= MAX_BOXES) {
            for (uint32_t c = run.first; c <= run.last; c++) add(Kind::Cluster, c, 1, box_width_);
        } else {
            const uint32_t hidden = count - 3;
            const int hidden_width = std::max(box_width_, mono.horizontalAdvance(QStringLiteral("+%1").arg(hidden)) + 18);
            add(Kind::Cluster, run.first, 1, box_width_);
            add(Kind::Cluster, run.first + 1, 1, box_width_);
            add(Kind::Hidden, run.first + 2, hidden, hidden_width);
            add(Kind::Cluster, run.last, 1, box_width_);
        }
        group.front().run_start = true;
        group.back().run_end = true;

        int group_width = 0;
        for (const Item& it : group) group_width += it.rect.width();
        int gx = place(group_width);
        for (Item& it : group) {
            it.rect.moveTo(gx, y);
            gx += it.rect.width();
            items.push_back(it);
        }
    }

    if (runs.size() > shown) {
        Item more;
        more.kind = Kind::More;
        more.count = static_cast<uint32_t>(runs.size() - shown);
        const int w = text.horizontalAdvance(tr("… %1 more runs").arg(more.count)) + 16;
        const int mx = place(w);
        more.rect = QRect(mx, y, w, BOX_H);
        items.push_back(more);
    }

    Item end;
    end.kind = Kind::End;
    const int w = std::max(BOX_H * 2, text.horizontalAdvance(endLabel()) + 24);
    const int ex = place(w);
    end.rect = QRect(ex, y, w, BOX_H);
    items.push_back(end);

    if (height) *height = y + BOX_H + PAD;
    if (min_width) *min_width = widest + 2 * PAD;
    return items;
}

void FATChainView::relayout() {
    int height = 0;
    int min_width = 0;
    items_ = buildItems(width(), &height, &min_width);
    hovered_ = -1;
    setMinimumWidth(min_width);
    setMinimumHeight(height);
    update();
}

void FATChainView::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (chain_ && event->size().width() != event->oldSize().width()) relayout();
}

QString FATChainView::endLabel() const {
    if (!chain_) return QString();
    const fat::FatEntry& last = chain_->last;
    switch (last.type) {
    case fat::EntryType::EOC: return tr("EOC");
    case fat::EntryType::Next: return QStringLiteral("↺ %1").arg(last.raw);
    case fat::EntryType::Free: return tr("FREE");
    case fat::EntryType::Bad: return tr("BAD");
    case fat::EntryType::Reserved: return QStringLiteral("→ %1").arg(last.raw);
    case fat::EntryType::ReadError: return tr("ERROR");
    }
    return QString();
}

void FATChainView::paintEvent(QPaintEvent*) {
    if (!chain_) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme::Colors& theme = Theme::colors();
    const QFont mono = Theme::monoFont(FONT_PT);
    QFont bold = font();
    bold.setPointSize(FONT_PT);
    bold.setBold(true);

    for (size_t i = 0; i < items_.size(); i++) {
        const Item& item = items_[i];
        switch (item.kind) {
        case Kind::Cluster:
        case Kind::Hidden: {
            if (!item.run_start) break;
            size_t j = i;
            while (!items_[j].run_end) j++;
            const QRectF strip = QRectF(item.rect.united(items_[j].rect)).adjusted(0.5, 0.5, -0.5, -0.5);
            QPainterPath path;
            path.addRoundedRect(strip, RADIUS, RADIUS);

            p.save();
            p.setClipPath(path);
            p.fillPath(path, runFill());
            for (size_t k = i; k <= j; k++) {
                const Item& cell = items_[k];
                const bool current = cell.kind == Kind::Cluster && cell.cluster == current_;
                const bool hovered = static_cast<int>(k) == hovered_;
                if (current) p.fillRect(cell.rect, theme.accent);
                else if (hovered) p.fillRect(cell.rect, hoverFill());
                if (k > i) {
                    p.setPen(QPen(runBorder(), 1));
                    p.drawLine(QPointF(cell.rect.left() + 0.5, strip.top()), QPointF(cell.rect.left() + 0.5, strip.bottom()));
                }
                if (cell.kind == Kind::Cluster) {
                    p.setFont(mono);
                    p.setPen(current ? theme.onAccent : theme.text);
                    p.drawText(cell.rect, Qt::AlignCenter, QString::number(cell.cluster));
                } else {
                    p.setFont(mono);
                    p.setPen(theme.muted);
                    p.drawText(cell.rect, Qt::AlignCenter, QStringLiteral("+%1").arg(cell.count));
                }
            }
            p.restore();

            p.setPen(QPen(runBorder(), 1));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            break;
        }
        case Kind::Arrow: {
            const QRectF r(item.rect);
            const double cy = r.center().y();
            const double x1 = r.left() + 6;
            const double x2 = r.right() - 6;
            p.setPen(QPen(theme.subtle, 1.5));
            p.drawLine(QPointF(x1, cy), QPointF(x2 - 4, cy));
            p.setPen(Qt::NoPen);
            p.setBrush(theme.subtle);
            const QPointF head[3] = {QPointF(x2, cy), QPointF(x2 - 6, cy - 4), QPointF(x2 - 6, cy + 4)};
            p.drawPolygon(head, 3);
            break;
        }
        case Kind::More: {
            QFont italic = font();
            italic.setPointSize(FONT_PT);
            italic.setItalic(true);
            p.setFont(italic);
            p.setPen(theme.muted);
            p.drawText(item.rect, Qt::AlignCenter, tr("… %1 more runs").arg(item.count));
            break;
        }
        case Kind::End: {
            const QColor color = chain_->broken ? theme.red : theme.blue;
            const QRectF r = QRectF(item.rect).adjusted(0.5, 0.5, -0.5, -0.5);
            p.setPen(QPen(Theme::mix(theme.surface, color, static_cast<int>(i) == hovered_ ? 1.0 : 0.6), 1));
            p.setBrush(Theme::mix(theme.surface, color, 0.15));
            p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
            p.setFont(bold);
            p.setPen(color);
            p.drawText(item.rect, Qt::AlignCenter, endLabel());
            break;
        }
        }
    }
}

int FATChainView::itemAt(const QPoint& pos) const {
    for (size_t i = 0; i < items_.size(); i++) {
        if (items_[i].kind != Kind::Arrow && items_[i].rect.contains(pos)) return static_cast<int>(i);
    }
    return -1;
}

QString FATChainView::tooltipFor(const Item& item) const {
    const bool has_click = isSignalConnected(QMetaMethod::fromSignal(&FATChainView::clusterClicked));
    switch (item.kind) {
    case Kind::Cluster: {
        const logic::ClusterRun& run = chain_->runs[item.run];
        return tr("Cluster %1\nRun %2 – %3 (%4 clusters)\n%5Double-click: raw bytes")
            .arg(item.cluster).arg(run.first).arg(run.last).arg(fmt::groupDigits(run.last - run.first + 1))
            .arg(has_click ? tr("Click: find it in the table\n") : QString());
    }
    case Kind::Hidden:
        return tr("%1 clusters not drawn: %2 – %3\n%4Double-click: raw bytes of %2")
            .arg(fmt::groupDigits(item.count)).arg(item.cluster).arg(item.cluster + item.count - 1)
            .arg(has_click ? tr("Click: find %1 in the table\n").arg(item.cluster) : QString());
    case Kind::More:
        return tr("Only the first %1 runs are drawn").arg(MAX_RUNS);
    case Kind::End:
        return fmt::qs(chain_->end);
    case Kind::Arrow:
        break;
    }
    return QString();
}

void FATChainView::mouseMoveEvent(QMouseEvent* event) {
    const int index = itemAt(event->pos());
    if (index != hovered_) {
        hovered_ = index;
        update();
    }
    const bool clickable = index >= 0 && (items_[index].kind == Kind::Cluster || items_[index].kind == Kind::Hidden);
    setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (index >= 0) QToolTip::showText(event->globalPosition().toPoint(), tooltipFor(items_[index]), this);
    else QToolTip::hideText();
}

void FATChainView::mousePressEvent(QMouseEvent* event) {
    const int index = itemAt(event->pos());
    if (event->button() != Qt::LeftButton || index < 0) return;
    const Item& item = items_[index];
    if (item.kind != Kind::Cluster && item.kind != Kind::Hidden) return;
    if (item.kind == Kind::Cluster) current_ = item.cluster;
    update();
    emit clusterClicked(item.cluster);
}

void FATChainView::mouseDoubleClickEvent(QMouseEvent* event) {
    const int index = itemAt(event->pos());
    if (event->button() != Qt::LeftButton || index < 0) return;
    const Item& item = items_[index];
    if (item.kind == Kind::Cluster || item.kind == Kind::Hidden) emit clusterActivated(item.cluster);
}

void FATChainView::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    hovered_ = -1;
    setCursor(Qt::ArrowCursor);
    update();
}
