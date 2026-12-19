#pragma once

#include <string>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/fat/fat_structures.h"

namespace fat {

std::vector<DirItem> read_dir(FileSystemContext&, uint32_t);
std::vector<DirItem> read_root_dir(FileSystemContext&);

// Long name, or the 8.3 one if it has no LFN
std::string get_item_name(const DirItem&);
std::string get_short_name(const DirEntry&);
uint32_t get_first_cluster(const DirItem&);
bool is_deleted(const DirItem&);
// Month and day are 0 when the date is not set
DosDateTime decode_dos_time(uint16_t day, uint16_t time);

} // namespace fat