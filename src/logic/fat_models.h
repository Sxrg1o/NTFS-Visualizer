#pragma once

// View models of the FAT-specific views 

#include <optional>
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
    std::optional<fat::FatEntry> other;     // In the other FAT, only if it differs
};

// The active FAT against the other copy
struct FATCopiesInfo {
    uint32_t n_fats = 0;
    uint32_t active = 0;
    uint32_t other = 0;
    bool mirrored = true;                   // Both should be equal
    uint64_t n_diffs = 0;
    std::vector<uint32_t> diff_clusters;    // The first ones, in order
    std::string summary;                    // "2 FATs · mirrored · identical"
    bool warning = false;                   // Not what the boot sector promises
};

struct FATEntryLayout {
    uint32_t cluster = 0;
    fat::FatEntry entry;
    std::optional<fat::FatEntry> other;     // In the other FAT, only if it differs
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

// 32 bytes of a directory: an LFN entry or the 8.3 one
struct DirSlot {
    std::string name;                       // "LFN 2", "8.3"
    std::string text;                       // Its part of the file name
    std::vector<uint8_t> raw_bytes;
    std::vector<BootSectorField> fields;    // relative offsets
};

struct DirEntryLayout {
    DirEntrySummary summary;
    std::string short_name;
    std::vector<DirSlot> disk_slots;     // In disk order: the 8.3 entry is the last one
    DirSlot all;                    // Every slot together
    FATChainInfo chain;
};

}
