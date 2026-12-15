#pragma once

#include <string>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

namespace ntfs {

// Decodes the signed "clusters or 2^-n bytes" encoding used by the entry and index size fields
uint32_t decode_record_size(uint8_t raw_value, uint64_t cluster_size);
// Decodes BootSector::sectors_x_cluster (values > 0x80 mean 2^(256 - value))
uint32_t decode_sectors_per_cluster(uint8_t raw_value);
bool is_ntfs_boot_sector(const uint8_t* sector, size_t size);
bool read_boot_sector(FileSystemContext&, std::string* error = nullptr);
BootSector get_boot_sector(FileSystemContext&);
void get_attr_def_info(FileSystemContext&);
void get_volume_info(FileSystemContext&);
bool initialize(FileSystemContext&, std::string* error = nullptr);

} // namespace ntfs
