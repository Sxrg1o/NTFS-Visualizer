#include "widgets/common/cluster_hex_dialog.h"

#include <QByteArray>
#include <QDialog>
#include <QLabel>
#include <QVBoxLayout>

#include <vector>

#include "logic/fs_handler.h"
#include "utils/format.h"
#include "widgets/common/hex_view.h"

void showClusterHexDialog(QWidget* parent, logic::FsHandler& handler, uint64_t cluster) {
    const std::vector<uint8_t> bytes = handler.raw_cluster_bytes(cluster);

    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Cluster #%1 - Raw Data").arg(fmt::groupDigits(cluster)));
    dialog.setMinimumSize(800, 600);
    auto* layout = new QVBoxLayout(&dialog);
    const uint64_t offset = handler.cluster_byte_offset(cluster);
    auto* info = new QLabel(QObject::tr("Byte offset in the volume: %1 (0x%2)")
                                .arg(fmt::groupDigits(offset))
                                .arg(offset, 0, 16), &dialog);
    auto* hex_view = new HexView(&dialog);
    hex_view->setData(QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size())));
    layout->addWidget(info);
    layout->addWidget(hex_view);
    dialog.exec();
}
