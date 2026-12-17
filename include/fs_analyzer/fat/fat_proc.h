#pragma once

// The FAT itself: decoding its entries and reading them from the active FAT

#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/fat/fat_structures.h"

namespace fat {

std::vector<FatEntry> read_fat_entries(FileSystemContext&, uint64_t, uint64_t);
// Reserved when the cluster does not exist, ReadError when the FAT cannot be read
FatEntry read_fat_entry(FileSystemContext&, uint64_t cluster);
// Entries of the clusters [first, first + count) with a single read
std::vector<FatEntry> read_fat_entries(FileSystemContext&, uint64_t first, uint64_t count);

// last is the entry of its last cluster, which tells why it stopped
struct ClusterChain {
    std::vector<uint32_t> clusters;
    FatEntry last;
};

// Follows the chain forward from first_cluster
ClusterChain get_entry_chain(FileSystemContext&, uint64_t first_cluster);

}
