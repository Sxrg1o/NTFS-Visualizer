#pragma once

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QStyledItemDelegate>
#include <QWidget>

#include <cstdint>
#include <functional>
#include <vector>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

// A colored byte range of the hex view (e.g. one field of a structure)
struct HexColorRange {
    uint64_t offset = 0;
    uint64_t size = 0;
    int color = 0;      // Index into HexView::palette colors (1..N), 0 = default
};

// Builds one color range per field, cycling through the palette
template <typename Container, typename OffsetFn, typename SizeFn>
std::vector<HexColorRange> makeColorRanges(const Container& fields, OffsetFn offset_of, SizeFn size_of);

// Paints the ASCII column with the same colors as the hex columns
class AsciiColorDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    AsciiColorDelegate(const QFont& font, QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    QFont font_;
};

// Paginated hex + ASCII viewer. Data is pulled on demand through a fetcher so
// arbitrarily large streams can be browsed.
class HexView : public QWidget {
    Q_OBJECT
public:
    using Fetcher = std::function<QByteArray(uint64_t offset, uint64_t size)>;

    static constexpr int PAGE_SIZE = 512;
    static constexpr int kColorCount = 6;
    static QColor color(int index);   // 1..kColorCount; 0 = default text color

    explicit HexView(QWidget* parent = nullptr);

    void setData(const QByteArray& data, const std::vector<HexColorRange>& colors = {});
    void loadDataPaginated(Fetcher fetcher, uint64_t total_size, const std::vector<HexColorRange>& colors = {});
    void highlightRange(uint64_t start_offset, uint64_t size);

    int colorAt(uint64_t offset) const;

private slots:
    void prevPage();
    void nextPage();
    void gotoOffset();
    void copyHex();
    void copyAscii();
    void applyThemeColors();

private:
    void refreshView();
    void populateTable();
    QByteArray selectedBytes() const;

    QFont hex_font_;
    QByteArray page_data_;
    std::vector<HexColorRange> colors_;
    Fetcher fetcher_;
    uint64_t total_size_ = 0;
    uint64_t current_offset_ = 0;

    QTableWidget* table_;
    QPushButton* prev_btn_;
    QPushButton* next_btn_;
    QLabel* offset_label_;
    QLineEdit* goto_input_;
};

template <typename Container, typename OffsetFn, typename SizeFn>
std::vector<HexColorRange> makeColorRanges(const Container& fields, OffsetFn offset_of, SizeFn size_of) {
    std::vector<HexColorRange> ranges;
    int i = 0;
    for (const auto& field : fields) {
        ranges.push_back({static_cast<uint64_t>(offset_of(field)), static_cast<uint64_t>(size_of(field)),
                          (i++ % HexView::kColorCount) + 1});
    }
    return ranges;
}
