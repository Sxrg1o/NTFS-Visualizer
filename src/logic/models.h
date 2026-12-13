#pragma once

// View models produced by the logic layer and consumed by the GUI.
// They are plain C++ (no Qt) so the logic can be reused and tested on its own.
// This header holds the models shared by every file system (FsHandler); the
// ones of a single file system live in their own header (ntfs_models.h).

#include <cstdint>
#include <string>
#include <vector>

#include "fs_analyzer/core/cluster_status.h"

namespace logic {

struct BootSectorField {
    std::string description;
    std::string value;
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct BootSectorInfo {
    std::vector<BootSectorField> fields;
    std::vector<uint8_t> raw_bytes;
};

struct DataAreaInfo {
    uint64_t total_clusters = 0;
    uint64_t cluster_size_bytes = 0;
    uint64_t total_size_bytes = 0;
    uint64_t clusters_per_page = 0;
    uint64_t total_pages = 0;
    uint64_t used_clusters = 0;     // Whole volume
    uint64_t free_clusters = 0;
    uint64_t bad_clusters = 0;
};

struct ClusterChunk {
    uint64_t start_cluster_index = 0;
    std::vector<ClusterStatus::Type> statuses;
    uint64_t used_clusters = 0;     // In this page
    uint64_t free_clusters = 0;
    uint64_t bad_clusters = 0;
};

} // namespace logic
