#pragma once

// The data area: cluster allocation (from the FAT) and cluster contents

#include <vector>

#include "fs_analyzer/core/cluster_status.h"
#include "fs_analyzer/core/context.h"
#include "fs_analyzer/fat/fat_structures.h"

namespace fat {

struct ClusterTotals {
    uint64_t used = 0;
    uint64_t free = 0;
    uint64_t bad = 0;
};

// Data clusters are numbered 2 .. total_clusters + 1; page p starts at 2 + p * CLUSTERS_X_CHUNK
uint64_t cluster_chunk_count(FileSystemContext&);
ClusterStatus analyze_clusters(FileSystemContext&, uint64_t chunk);
ClusterTotals count_clusters(FileSystemContext&);

// Absolute byte offset of a data cluster (cluster 2 is the first one of the data area)
uint64_t cluster_offset(const FATImage&, uint64_t cluster_number);
// Contents of a data cluster; empty if it does not exist
std::vector<uint8_t> read_raw_cluster(FileSystemContext&, uint64_t cluster_number);

}
