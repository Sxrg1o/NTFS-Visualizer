#include "fs_analyzer/fat/cluster_proc.h"
#include "fs_analyzer/fat/fat_proc.h"
#include "fs_analyzer/utils/bits.h"

#include <algorithm>

namespace fat {

/*****  Reading cluster info  *****/

uint64_t cluster_chunk_count(FileSystemContext& context) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    return utils::ceil_div(image_meta.total_clusters, CLUSTERS_X_CHUNK);
}

// FAT entry of each cluster says whether it is free, bad or used
ClusterStatus analyze_clusters(FileSystemContext& context, uint64_t chunk) {
    ClusterStatus status;
    const auto& image_meta = std::get<FATImage>(context.metadata);

    const uint64_t chunks = cluster_chunk_count(context);
    if (chunks == 0) return status;
    if (chunk >= chunks) chunk = chunks - 1;

    const uint64_t start_cluster = 2 + chunk * CLUSTERS_X_CHUNK;
    const uint64_t end_cluster = std::min<uint64_t>(start_cluster + CLUSTERS_X_CHUNK, image_meta.total_clusters + 2);
    status.start_cluster = start_cluster;
    status.clusters.assign(end_cluster - start_cluster, ClusterStatus::FREE);

    const std::vector<FatEntry> entries = read_fat_entries(context, start_cluster, end_cluster - start_cluster);
    for (size_t i = 0; i < entries.size(); i++) {
        if (entries[i].type == Bad) status.clusters[i] = ClusterStatus::BAD;
        else if (entries[i].type != Free) status.clusters[i] = ClusterStatus::USED;
    }
    return status;
}

ClusterTotals count_clusters(FileSystemContext& context) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    const uint64_t end_total = image_meta.total_clusters + 2;
    constexpr uint64_t CLUSTERS_PER_BLOCK = 1ULL << 18;   // At most 1 MiB of FAT32 per read

    ClusterTotals totals;
    for (uint64_t start = 2; start < end_total; start += CLUSTERS_PER_BLOCK) {
        const uint64_t expected = std::min(CLUSTERS_PER_BLOCK, end_total - start);
        const std::vector<FatEntry> entries = read_fat_entries(context, start, expected);
        for (const FatEntry& entry : entries) {
            if (entry.type == Free) totals.free++;
            else if (entry.type == Bad) totals.bad++;
            else totals.used++;
        }
        if (entries.size() < expected) {   // the rest counts as free
            totals.free += end_total - start - entries.size();
            break;
        }
    }
    return totals;
}

/*****  Cluster contents  *****/

uint64_t cluster_offset(const FATImage& image_meta, uint64_t cluster_number) {
    if (cluster_number < 2) return image_meta.data_offset;
    return image_meta.data_offset + (cluster_number - 2) * image_meta.cluster_size;
}

std::vector<uint8_t> read_raw_cluster(FileSystemContext& context, uint64_t cluster_number) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    std::vector<uint8_t> data;
    if (cluster_number < 2 || cluster_number > image_meta.total_clusters + 1) return data;

    data.resize(image_meta.cluster_size);
    const int64_t got = context.reader->read_at(cluster_offset(image_meta, cluster_number), data.data(), data.size());
    data.resize(got > 0 ? static_cast<size_t>(got) : 0);
    return data;
}

} // namespace fat
