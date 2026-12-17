#pragma once

// View models of the FAT-specific views 

#include <vector>

#include "fs_analyzer/fat/fat_structures.h"

namespace logic {

struct ClusterRun {
    uint32_t first = 0;
    uint32_t last = 0;
};

struct FATChainInfo {
    std::vector<ClusterRun> runs;
    uint64_t n_clusters = 0;
    fat::FatEntry last;
};

struct FATEntrySummary {
    uint32_t number = 0;
    uint32_t raw = 0;
    fat::EntryType type = fat::EntryType::Free;
};

struct FATEntryLayout {
    uint32_t cluster = 0;
    fat::FatEntry entry;
    FATChainInfo chain;
};

}
