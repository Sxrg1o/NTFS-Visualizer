#include <vector>

#include "../../../include/fs_analyzer/ntfs/clusterProc.h"
#include "../../../include/fs_analyzer/core/context.h"
#include "../../../include/fs_analyzer/utils/StructReader.h"
#include "../../../include/fs_analyzer/utils/HexPrinter.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../../../include/fs_analyzer/ntfs/entryProc.h"
#include "../../../include/fs_analyzer/ntfs/attrProc.h"

/*****  Reading boot sector  *****/

// Reading boot sector and storing some information in the global image struct
bool read_boot_sector(FileSystemContext& context) {
    BootSector bs = {};
    context.reader->seek(0, false);    // Boot sector always at offset 0 (cluster 0 sector 0)
    if (!StructReader::read(bs, context.reader.get())) {
        std::cerr << "Error reading file/partition" << std::endl;
        return false;
    }

    if(!std::holds_alternative<NTFSImage>(context.metadata)) return false;

    auto &image_meta = std::get<NTFSImage>(context.metadata);
    image_meta.boot_sector_info = bs;

    // Process entry size
    int8_t signed_entry_size = static_cast<int8_t>(bs.entry_size); // Interpret as signed

    uint32_t real_entry_size;
    if (signed_entry_size < 0) {
        real_entry_size = 1 << -signed_entry_size; // 2^(-entry_size) for negative values
    } else {
        real_entry_size = signed_entry_size * image_meta.boot_sector_info.bytes_x_sector
            * image_meta.boot_sector_info.sectors_x_cluster; // entry_size in clusters
    }

    image_meta.entry_size = real_entry_size;

    return true;
}

/*py::dict boot_sector_dict(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    const auto& bs = image_meta.boot_sector_info;
    py::dict result;

    // Convert jump instruction to hex string
    std::stringstream ss;
    ss << std::hex << std::uppercase;
    for(int i = 0; i < 3; i++) {
        ss << std::setw(2) << std::setfill('0') << static_cast<int>(bs.jump_instruction[i]) << " ";
    }

    result["jump_instruction"] = ss.str();
    result["oem_name"] = std::string(reinterpret_cast<char*>(&bs.oem_name), 8);
    result["bytes_x_sector"] = bs.bytes_x_sector;
    result["sectors_x_cluster"] = static_cast<int>(bs.sectors_x_cluster);
    result["reserved_sectors"] = bs.reserved_sectors;
    result["media_descriptor"] = static_cast<std::string>(std::to_string(bs.media_descriptor));
    result["sectors_x_volume"] = bs.sectors_x_volume;
    result["cluster_MFT_start"] = bs.cluster_MFT_start;
    result["cluster_MFTMirr_start"] = bs.cluster_MFTMirr_start;
    result["entry_size"] = static_cast<int>(bs.entry_size);
    result["index_size"] = static_cast<int>(bs.index_size);
    result["serial_number"] = bs.serial_number;

    return result;
}*/

// Raw boot sector
std::string boot_sector_hex(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    const auto& bs = image_meta.boot_sector_info;
    std::stringstream ss;
    HexPrinter::print(bs, ss);
    return ss.str();
}

/*****  Reading cluster info  *****/

// Checking cluster status (BAD, FREE, USED) in a chunk
ClusterStatus analyze_clusters(FileSystemContext& context, uint64_t chunk) {
    ClusterStatus status;
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    uint64_t total_clusters = image_meta.boot_sector_info.sectors_x_volume / image_meta.boot_sector_info.sectors_x_cluster;
    uint64_t max_chunks = (total_clusters + CLUSTERS_X_CHUNK - 1) / CLUSTERS_X_CHUNK;

    if (chunk >= max_chunks) {
        chunk = max_chunks - 1;
    }

    uint64_t start_cluster = chunk * CLUSTERS_X_CHUNK;
    uint64_t end_cluster = std::min(start_cluster + CLUSTERS_X_CHUNK, total_clusters);
    uint64_t clusters_this_chunk = end_cluster - start_cluster;

    // Read $Bitmap file
    MFTEntry bitmap_entry = read_mft_entry(context, MDF_BITMAP);
    MFTAttr* data_attr = find_attribute(bitmap_entry, ATTR_DATA, 0);
    DataAttr bitmap_data = read_data_attribute(context, data_attr, MDF_BITMAP);

    uint64_t start_byte = start_cluster / 8;

    // Reading $DATA from the bitmap
    std::vector<uint8_t> bitmap_portion = read_data_portion(context, bitmap_data, chunk, clusters_this_chunk, MDF_BITMAP);

    if (bitmap_portion.empty()) {
        status.clusters.resize(clusters_this_chunk, ClusterStatus::FREE);
        return status;
    }
    status.clusters.resize(clusters_this_chunk);

    for (uint64_t i = 0; i < clusters_this_chunk; i++) {
        uint64_t current_cluster = start_cluster + i;
        uint64_t byte_pos = (current_cluster / 8) - start_byte;
        uint8_t bit_pos = current_cluster % 8;

        bool is_allocated = (bitmap_portion[byte_pos] & (1 << bit_pos)) != 0;
        status.clusters[i] = is_allocated ? ClusterStatus::USED : ClusterStatus::FREE;
    }

    // Reading $BadClus file to check BAD clusters
    MFTEntry bad_clus_entry = read_mft_entry(context, MDF_BADCL);
    MFTAttr* bad_clus_attr = find_attribute(bad_clus_entry, ATTR_DATA, 2);
    DataAttr bad_clus_data = read_data_attribute(context, bad_clus_attr, MDF_BADCL);

    uint64_t absolute_cluster = 0;
    uint64_t physical_cluster = 0;

    for (const auto& run : bad_clus_data.runs) {
        if (run.cluster_count == 0) continue;       // Ignore sparse runs ($BadClus's $DATA -> $Bad attribute is sparse)

        if (run.cluster_offset != 0) {
            physical_cluster += run.cluster_offset;
            uint64_t run_start = physical_cluster;
            uint64_t run_end = run_start + run.cluster_count;

            if (run_start < end_cluster && run_end > start_cluster) {
                uint64_t intersection_start = std::max(run_start, start_cluster);
                uint64_t intersection_end = std::min(run_end, end_cluster);

                for (uint64_t cluster = intersection_start; cluster < intersection_end; cluster++) {
                    uint64_t index = cluster - start_cluster;
                    if (index < status.clusters.size()) {
                        status.clusters[index] = ClusterStatus::BAD;
                    }
                }
            }
        }
        absolute_cluster += run.cluster_count;
    }

    return status;
}

// Getting raw cluster info
std::string get_cluster_raw(FileSystemContext& context, uint64_t cluster) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    uint64_t size = image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster;
    uint64_t offset = cluster * size;
    std::vector<uint8_t> data;

    context.reader->seek(offset, false);
    data.resize(size);
    context.reader->read(data.data(), size);

    std::stringstream ss;
    HexPrinter::print(data, ss);
    return ss.str();
}
