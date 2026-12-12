#include "widgets/common/hex_view.h"

#include "theme/theme.h"

#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

namespace {

constexpr int kAsciiColumn = 17;
constexpr int kBytesRole = Qt::UserRole;        // QByteArray with the bytes of the row
constexpr int kColorsRole = Qt::UserRole + 1;   // QByteArray with one color index per byte

QChar printable(uint8_t byte) {
    return (byte >= 32 && byte <= 126) ? QChar(byte) : QChar('.');
}

} // namespace

QColor HexView::color(int index) {
    const Theme::Colors& theme = Theme::colors();
    switch (index) {
        case 1: return theme.blue;
        case 2: return theme.green;
        case 3: return theme.yellow;
        case 4: return theme.red;
        case 5: return theme.purple;
        case 6: return theme.teal;
        default: return theme.text;
    }
}

/***** ASCII delegate *****/

AsciiColorDelegate::AsciiColorDelegate(const QFont& font, QObject* parent)
    : QStyledItemDelegate(parent), font_(font) {}

void AsciiColorDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    const QByteArray bytes = index.data(kBytesRole).toByteArray();
    const QByteArray colors = index.data(kColorsRole).toByteArray();
    if (index.column() != kAsciiColumn || bytes.isEmpty()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    painter->save();
    painter->setFont(font_);
    const bool selected = option.state & QStyle::State_Selected;
    // Same selection colors as the hex cells (styles.css, #hexTableView::item:selected)
    painter->fillRect(option.rect, selected ? Theme::colors().accent : option.palette.base().color());

    const QFontMetrics metrics(font_);
    int x = option.rect.left() + 2;
    const int baseline = option.rect.top() + metrics.ascent() + (option.rect.height() - metrics.height()) / 2;

    for (int i = 0; i < bytes.size(); i++) {
        const QChar ch = printable(static_cast<uint8_t>(bytes[i]));
        const int color_index = i < colors.size() ? static_cast<uint8_t>(colors[i]) : 0;
        painter->setPen(selected ? Theme::colors().onAccent : HexView::color(color_index));
        painter->drawText(x, baseline, QString(ch));
        x += metrics.horizontalAdvance(ch);
    }
    painter->restore();
}

QSize AsciiColorDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    if (index.column() != kAsciiColumn) return QStyledItemDelegate::sizeHint(option, index);
    const QFontMetrics metrics(font_);
    return QSize(metrics.horizontalAdvance('W') * 16 + 4, metrics.height() + 4);
}

/***** Hex view *****/

HexView::HexView(QWidget* parent) : QWidget(parent) {
    hex_font_ = Theme::monoFont(11);

    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(0, 0, 0, 0);
    main_layout->setSpacing(5);

    auto* toolbar = new QHBoxLayout();
    auto* copy_hex = new QPushButton(tr("Copy Hex"), this);
    auto* copy_ascii = new QPushButton(tr("Copy ASCII"), this);

    prev_btn_ = new QPushButton(QStringLiteral("◄"), this);
    prev_btn_->setFixedWidth(30);
    prev_btn_->setStyleSheet("padding: 2px; font-weight: bold;");
    next_btn_ = new QPushButton(QStringLiteral("►"), this);
    next_btn_->setFixedWidth(30);
    next_btn_->setStyleSheet("padding: 2px; font-weight: bold;");

    offset_label_ = new QLabel("0 / 0 bytes", this);
    offset_label_->setObjectName("hexOffsetLabel");
    offset_label_->setAlignment(Qt::AlignCenter);

    goto_input_ = new QLineEdit(this);
    goto_input_->setPlaceholderText(tr("Go to offset (hex)..."));
    goto_input_->setFixedWidth(150);
    auto* goto_btn = new QPushButton(tr("Go"), this);

    toolbar->addWidget(copy_hex);
    toolbar->addWidget(copy_ascii);
    toolbar->addStretch();
    toolbar->addWidget(prev_btn_);
    toolbar->addWidget(offset_label_);
    toolbar->addWidget(next_btn_);
    toolbar->addSpacing(10);
    toolbar->addWidget(goto_input_);
    toolbar->addWidget(goto_btn);
    main_layout->addLayout(toolbar);

    table_ = new QTableWidget(this);
    table_->setObjectName("hexTableView");
    table_->setFont(hex_font_);
    table_->setColumnCount(18);
    table_->verticalHeader()->setVisible(false);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    QStringList headers{tr("Offset")};
    for (int i = 0; i < 16; i++) headers << QStringLiteral("%1").arg(i, 2, 16, QLatin1Char('0')).toUpper();
    headers << tr("ASCII");
    table_->setHorizontalHeaderLabels(headers);

    const QFontMetrics metrics(hex_font_);
    QHeaderView* header = table_->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    // Wide enough for any two hex digits plus the stylesheet item padding (no eliding)
    table_->setTextElideMode(Qt::ElideNone);
    for (int i = 1; i <= 16; i++) table_->setColumnWidth(i, metrics.horizontalAdvance("WW") + 16);
    table_->setColumnWidth(kAsciiColumn, (metrics.horizontalAdvance('W') + 8) * 16);
    header->setSectionResizeMode(kAsciiColumn, QHeaderView::Stretch);
    table_->setItemDelegateForColumn(kAsciiColumn, new AsciiColorDelegate(hex_font_, this));
    main_layout->addWidget(table_);

    connect(prev_btn_, &QPushButton::clicked, this, &HexView::prevPage);
    connect(next_btn_, &QPushButton::clicked, this, &HexView::nextPage);
    connect(goto_btn, &QPushButton::clicked, this, &HexView::gotoOffset);
    connect(goto_input_, &QLineEdit::returnPressed, this, &HexView::gotoOffset);
    connect(copy_hex, &QPushButton::clicked, this, &HexView::copyHex);
    connect(copy_ascii, &QPushButton::clicked, this, &HexView::copyAscii);
    connect(&Theme::instance(), &Theme::changed, this, &HexView::applyThemeColors);
}

// Byte colors are stored in the items: repaint them with the new theme
void HexView::applyThemeColors() {
    for (int row = 0; row < table_->rowCount(); row++) {
        const uint64_t row_offset = current_offset_ + static_cast<uint64_t>(row) * 16;
        for (int i = 0; i < 16; i++) {
            QTableWidgetItem* item = table_->item(row, i + 1);
            if (!item || item->text().isEmpty()) continue;
            const int color_index = colorAt(row_offset + static_cast<uint64_t>(i));
            if (color_index > 0) item->setForeground(color(color_index));
            else item->setData(Qt::ForegroundRole, QVariant());
        }
    }
    table_->viewport()->update();
}

void HexView::setData(const QByteArray& data, const std::vector<HexColorRange>& colors) {
    loadDataPaginated([data](uint64_t offset, uint64_t size) {
        if (offset >= static_cast<uint64_t>(data.size())) return QByteArray();
        return data.mid(static_cast<qsizetype>(offset), static_cast<qsizetype>(size));
    }, static_cast<uint64_t>(data.size()), colors);
}

void HexView::loadDataPaginated(Fetcher fetcher, uint64_t total_size, const std::vector<HexColorRange>& colors) {
    fetcher_ = std::move(fetcher);
    total_size_ = total_size;
    colors_ = colors;
    current_offset_ = 0;
    refreshView();
}

int HexView::colorAt(uint64_t offset) const {
    for (const HexColorRange& range : colors_) {
        if (offset >= range.offset && offset < range.offset + range.size) return range.color;
    }
    return 0;
}

void HexView::refreshView() {
    page_data_ = fetcher_ ? fetcher_(current_offset_, PAGE_SIZE) : QByteArray();
    const uint64_t end = current_offset_ + static_cast<uint64_t>(page_data_.size());
    prev_btn_->setEnabled(current_offset_ > 0);
    next_btn_->setEnabled(end < total_size_);
    offset_label_->setText(QStringLiteral("%1 - %2 / %3").arg(current_offset_).arg(end).arg(total_size_));
    populateTable();
}

void HexView::prevPage() {
    if (current_offset_ == 0) return;
    current_offset_ = current_offset_ >= PAGE_SIZE ? current_offset_ - PAGE_SIZE : 0;
    refreshView();
}

void HexView::nextPage() {
    if (current_offset_ + PAGE_SIZE >= total_size_) return;
    current_offset_ += PAGE_SIZE;
    refreshView();
}

void HexView::populateTable() {
    table_->clearContents();
    const int rows = static_cast<int>((page_data_.size() + 15) / 16);
    table_->setRowCount(rows);

    for (int row = 0; row < rows; row++) {
        const uint64_t row_offset = current_offset_ + static_cast<uint64_t>(row) * 16;
        auto* offset_item = new QTableWidgetItem(QStringLiteral("%1").arg(row_offset, 8, 16, QLatin1Char('0')).toUpper());
        offset_item->setFont(hex_font_);
        table_->setItem(row, 0, offset_item);

        const QByteArray chunk = page_data_.mid(row * 16, 16);
        QByteArray row_colors(chunk.size(), 0);
        for (int i = 0; i < 16; i++) {
            if (i >= chunk.size()) {
                table_->setItem(row, i + 1, new QTableWidgetItem());
                continue;
            }
            const int color_index = colorAt(row_offset + static_cast<uint64_t>(i));
            row_colors[i] = static_cast<char>(color_index);
            auto* item = new QTableWidgetItem(QStringLiteral("%1").arg(static_cast<uint8_t>(chunk[i]), 2, 16, QLatin1Char('0')).toUpper());
            item->setTextAlignment(Qt::AlignCenter);
            // Uncolored bytes keep no brush, so they use the theme's text color
            if (color_index > 0) item->setForeground(color(color_index));
            table_->setItem(row, i + 1, item);
        }

        auto* ascii_item = new QTableWidgetItem();
        ascii_item->setData(kBytesRole, chunk);
        ascii_item->setData(kColorsRole, row_colors);
        ascii_item->setFont(hex_font_);
        table_->setItem(row, kAsciiColumn, ascii_item);
    }
}

void HexView::highlightRange(uint64_t start_offset, uint64_t size) {
    if (size == 0) return;
    if (start_offset < current_offset_ || start_offset >= current_offset_ + PAGE_SIZE) {
        current_offset_ = (start_offset / PAGE_SIZE) * PAGE_SIZE;
        refreshView();
    }
    if (page_data_.isEmpty()) return;

    const uint64_t rel_start = start_offset - current_offset_;
    const uint64_t rel_end = std::min<uint64_t>(static_cast<uint64_t>(page_data_.size()) - 1,
                                                start_offset + size - 1 - current_offset_);
    if (rel_start > rel_end) return;

    const int start_row = static_cast<int>(rel_start / 16);
    const int end_row = static_cast<int>(rel_end / 16);

    table_->clearSelection();
    // Select byte by byte so multi-row ranges do not include unrelated columns
    for (int row = start_row; row <= end_row; row++) {
        const int first_col = row == start_row ? static_cast<int>(rel_start % 16) + 1 : 1;
        const int last_col = row == end_row ? static_cast<int>(rel_end % 16) + 1 : 16;
        table_->setRangeSelected(QTableWidgetSelectionRange(row, first_col, row, last_col), true);
        table_->setRangeSelected(QTableWidgetSelectionRange(row, kAsciiColumn, row, kAsciiColumn), true);
    }
    if (QTableWidgetItem* item = table_->item(start_row, 0)) {
        table_->scrollToItem(item, QAbstractItemView::PositionAtTop);
    }
}

QByteArray HexView::selectedBytes() const {
    std::set<int> positions;
    for (const QModelIndex& index : table_->selectionModel()->selectedIndexes()) {
        if (index.column() >= 1 && index.column() <= 16) {
            const int pos = index.row() * 16 + index.column() - 1;
            if (pos < page_data_.size()) positions.insert(pos);
        }
    }
    QByteArray out;
    for (int pos : positions) out.append(page_data_[pos]);
    return out;
}

void HexView::copyHex() {
    const QByteArray data = selectedBytes();
    if (!data.isEmpty()) QApplication::clipboard()->setText(QString::fromLatin1(data.toHex(' ')));
}

void HexView::copyAscii() {
    const QByteArray data = selectedBytes();
    if (data.isEmpty()) return;
    QString text;
    for (char c : data) text.append(printable(static_cast<uint8_t>(c)));
    QApplication::clipboard()->setText(text);
}

void HexView::gotoOffset() {
    QString text = goto_input_->text().trimmed();
    if (text.startsWith("0x", Qt::CaseInsensitive)) text = text.mid(2);
    bool ok = false;
    const uint64_t offset = text.toULongLong(&ok, 16);
    if (!ok) {
        QMessageBox::warning(this, tr("Error"), tr("Invalid offset."));
        return;
    }
    if (offset >= total_size_) {
        QMessageBox::warning(this, tr("Error"), tr("Offset out of range."));
        return;
    }
    highlightRange(offset, 1);
}
