#pragma once

#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

namespace ntfs {

// Clusters per page of the data area view
constexpr uint64_t CLUSTERS_X_CHUNK = 1024;

struct ClusterTotals {
    uint64_t used = 0;
    uint64_t free = 0;
    uint64_t bad = 0;
};

// Status of the clusters [chunk * CLUSTERS_X_CHUNK, (chunk + 1) * CLUSTERS_X_CHUNK)
ClusterStatus analyze_clusters(FileSystemContext&, uint64_t chunk);
uint64_t cluster_chunk_count(FileSystemContext&);
// Whole-volume counters from $Bitmap and $BadClus
ClusterTotals count_clusters(FileSystemContext&);
std::vector<uint8_t> read_raw_cluster(FileSystemContext&, uint64_t);

} // namespace ntfs
