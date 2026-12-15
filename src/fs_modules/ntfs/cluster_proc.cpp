#include "fs_analyzer/ntfs/cluster_proc.h"

#include <algorithm>

#include "fs_analyzer/ntfs/attr_proc.h"

namespace ntfs {

/*****  Reading cluster info  *****/

namespace {

// Popcount of a byte without relying on compiler builtins
uint8_t bits_set(uint8_t v) {
    uint8_t count = 0;
    while (v) { v &= static_cast<uint8_t>(v - 1); count++; }
    return count;
}

} // namespace

uint64_t cluster_chunk_count(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    return (image_meta.total_clusters + CLUSTERS_X_CHUNK - 1) / CLUSTERS_X_CHUNK;
}

// Checking cluster status (BAD, FREE, USED) in a chunk of CLUSTERS_X_CHUNK clusters
ClusterStatus analyze_clusters(FileSystemContext& context, uint64_t chunk) {
    ClusterStatus status;
    const auto& image_meta = std::get<NTFSImage>(context.metadata);

    const uint64_t chunks = cluster_chunk_count(context);
    if (chunks == 0) return status;
    if (chunk >= chunks) chunk = chunks - 1;

    // Only clusters that really exist: the bitmap is padded to a multiple of 8 bytes
    const uint64_t start_cluster = chunk * CLUSTERS_X_CHUNK;
    const uint64_t end_cluster = std::min<uint64_t>(start_cluster + CLUSTERS_X_CHUNK, image_meta.total_clusters);
    status.start_cluster = start_cluster;
    status.clusters.assign(end_cluster - start_cluster, ClusterStatus::FREE);

    // $Bitmap: bit n of the stream is cluster n
    const uint64_t start_byte = start_cluster / 8;
    const uint64_t end_byte = (end_cluster + 7) / 8;
    std::vector<uint8_t> bitmap = read_data_portion(context, image_meta.volume_bitmap, start_byte, end_byte - start_byte);

    for (uint64_t cluster = start_cluster; cluster < end_cluster; cluster++) {
        const uint64_t byte_index = cluster / 8 - start_byte;
        if (byte_index >= bitmap.size()) break;
        if ((bitmap[byte_index] >> (cluster % 8)) & 1) {
            status.clusters[cluster - start_cluster] = ClusterStatus::USED;
        }
    }

    // $BadClus:$Bad: real (non-sparse) runs map bad clusters; LCNs are absolute
    for (const DataRun& run : image_meta.bad_cluster_runs) {
        const uint64_t run_start = static_cast<uint64_t>(run.cluster_offset);
        const uint64_t run_end = run_start + run.cluster_count;
        const uint64_t from = std::max(run_start, start_cluster);
        const uint64_t to = std::min(run_end, end_cluster);
        for (uint64_t cluster = from; cluster < to; cluster++) {
            status.clusters[cluster - start_cluster] = ClusterStatus::BAD;
        }
    }

    return status;
}

ClusterTotals count_clusters(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    ClusterTotals totals;
    const uint64_t total = image_meta.total_clusters;
    const uint64_t bitmap_bytes = (total + 7) / 8;
    const uint64_t block = 1 << 20;   // 1 MiB of bitmap = 8M clusters per read

    for (uint64_t offset = 0; offset < bitmap_bytes; offset += block) {
        std::vector<uint8_t> bitmap = read_data_portion(context, image_meta.volume_bitmap, offset,
                                                        std::min(block, bitmap_bytes - offset));
        for (size_t i = 0; i < bitmap.size(); i++) {
            uint8_t byte = bitmap[i];
            const uint64_t first_cluster = (offset + i) * 8;
            if (first_cluster + 8 > total) {   // Ignore padding bits past the last cluster
                byte &= static_cast<uint8_t>((1u << (total - first_cluster)) - 1);
            }
            totals.used += bits_set(byte);
        }
    }

    for (const DataRun& run : image_meta.bad_cluster_runs) totals.bad += run.cluster_count;
    totals.used = totals.used >= totals.bad ? totals.used - totals.bad : 0;   // Bad clusters are also marked in $Bitmap
    totals.free = total - totals.used - totals.bad;
    return totals;
}

// Getting raw cluster info
std::vector<uint8_t> read_raw_cluster(FileSystemContext& context, uint64_t cluster_number) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    std::vector<uint8_t> data;
    if (cluster_number >= image_meta.total_clusters) return data;

    data.resize(image_meta.cluster_size);
    const int64_t got = context.reader->read_at(cluster_number * image_meta.cluster_size, data.data(), data.size());
    data.resize(got > 0 ? static_cast<size_t>(got) : 0);
    return data;
}

} // namespace ntfs
