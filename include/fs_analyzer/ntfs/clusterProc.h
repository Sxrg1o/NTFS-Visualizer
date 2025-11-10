#pragma once

#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/core/read.h"
#include "fs_analyzer/core/context.h"

#define CLUSTERS_X_CHUNK 1024

ClusterStatus analyze_clusters(FileSystemContext&, uint64_t);
std::vector<uint8_t> read_raw_cluster(FileSystemContext&, uint64_t);
