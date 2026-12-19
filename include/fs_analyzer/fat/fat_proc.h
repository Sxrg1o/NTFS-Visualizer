#pragma once

// The FAT itself: decoding its entries and reading them from the active FAT

#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/fat/fat_structures.h"

namespace fat {

// Reserved when the cluster does not exist, ReadError when the FAT cannot be read
FatEntry read_fat_entry(FileSystemContext&, uint64_t cluster);
// Entries of the clusters [first, first + count) with a single read
std::vector<FatEntry> read_fat_entries(FileSystemContext&, uint64_t first, uint64_t count);

// last is the entry of its last cluster, which tells why it stopped
struct ClusterChain {
    std::vector<uint32_t> clusters;
    FatEntry last;
};

struct FATDiff {
    uint32_t cluster = 0;
    FatEntry active;
    FatEntry other;
};

struct FATComparison {
    std::vector<FATDiff> diffs;     // At most 10000
    uint64_t total = 0;
    bool complete = true;           // false if one of the FATs could not be read to the end
};

// Read from a specific FAT
std::vector<FatEntry> read_fat_entries(FileSystemContext& context, uint64_t first, uint64_t count, uint32_t fat_index);

// Clusters whose entry in that FAT is not the one of the active FAT
FATComparison compare_fat(FileSystemContext& context, uint32_t fat_index);

// Follows the chain forward from first_cluster
ClusterChain get_entry_chain(FileSystemContext&, uint64_t first_cluster);

}
