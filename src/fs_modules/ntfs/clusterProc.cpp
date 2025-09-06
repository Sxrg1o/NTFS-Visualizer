#include <vector>

#include "../../../include/fs_analyzer/ntfs/clusterProc.h"
#include "../../../include/fs_analyzer/core/context.h"
#include "../../../include/fs_analyzer/utils/HexPrinter.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../../../include/fs_analyzer/ntfs/entryProc.h"
#include "../../../include/fs_analyzer/ntfs/attrProc.h"

/*****  Reading cluster info  *****/

// Checking cluster status (BAD, FREE, USED) in a chunk
ClusterStatus analyze_clusters(FileSystemContext& context, uint64_t chunk) {
    ClusterStatus status;
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    uint64_t bytes_per_chunk = (image_meta.boot_sector_info.sectors_x_cluster * image_meta.boot_sector_info.bytes_x_sector / 8) / 8; // Reading cluster-sized chunks

    // Read $Bitmap file
    MFTEntry bitmap_entry = read_mft_entry(context, MDF_BITMAP);
    MFTAttr* data_attr = find_attribute(bitmap_entry, ATTR_DATA, 0);
    DataAttr bitmap_data = read_data_attribute(context, data_attr, MDF_BITMAP);

    uint64_t max_chunks = bitmap_data.logical_size / bytes_per_chunk; // This is how much clusters there are in bitmap non-resident $Data Attribute

    // If too much... read last chunk
    if (chunk >= max_chunks) {
        std::cout << "Limit reached" << std::endl;
        chunk = max_chunks - 1;
    }

    uint64_t start_byte = chunk * bytes_per_chunk;
    uint64_t end_byte = std::min(start_byte + bytes_per_chunk, bitmap_data.logical_size);
    uint64_t bytes_this_chunk = end_byte - start_byte;
    uint64_t clusters_this_chunk = bytes_this_chunk * 8;

    uint64_t start_cluster = start_byte * 8;
    uint64_t end_cluster = end_byte * 8;

    // Reading $DATA from the bitmap
    std::vector<uint8_t> bitmap_portion = read_data_portion(context, bitmap_data, start_byte, bytes_this_chunk, MDF_BITMAP);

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
std::vector<uint8_t> read_raw_cluster(FileSystemContext& context, uint64_t cluster_number) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    uint64_t cluster_size = image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster;
    uint64_t offset = cluster_number * cluster_size;

    std::vector<uint8_t> data;

    if (context.reader->seek(offset, false) >= 0) {
        data.resize(cluster_size);
        context.reader->read(data.data(), cluster_size);
    }

    return data;
}
