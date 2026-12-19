#pragma once

// View models of the FAT-specific views 

#include <string>
#include <vector>

#include "fs_analyzer/fat/fat_structures.h"
#include "logic/models.h"

namespace logic {

struct ClusterRun {
    uint32_t first = 0;
    uint32_t last = 0;
};

struct FATChainInfo {
    std::vector<ClusterRun> runs;
    uint64_t n_clusters = 0;
    fat::FatEntry last;     // why chain ends
    std::string summary;    // "14–16 → 20–22 → 26–28"
    std::string end;
    bool broken = false;    // Does not end in an EOC mark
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

struct DirEntrySummary {
    uint32_t index = 0;
    std::string name;
    bool is_directory = false;
    bool is_volume_label = false;
    bool is_deleted = false;
    uint32_t first_cluster = 0;
    uint32_t size = 0;              // 0 for directories
    std::string modified;
};

struct DirEntryLayout {
    DirEntrySummary summary;
    std::string short_name;
    std::vector<uint8_t> raw_bytes;         // LFN entries and 8.3 entry
    std::vector<BootSectorField> fields;    // relative offsets
    FATChainInfo chain;
};

}
