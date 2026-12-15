// We need reserved area size (location is sector 0)
// Fat32 may have many sectors
// FAT area has one or more FATs, FAT * sizeof FAT
// Data area, sector after fat area, size = total sectors - start sector address

// For type of fat check number of clusters
// ( (num_entries_root*32) + (bytes_per_sector-1) ) / bytes_per_sector = rootdir_size
// 0 for fat32
// result = total_sectors - reserved_sectors - num_fat * fat_size - rootdir_size
// result < 4085 - FAT12
// 4085 <= result < 65525 - FAT16
// 65525 <= result - FAT32

#include "fs_analyzer/fat/boot_proc.h"

namespace fat {
bool is_fat_boot_sector(const uint8_t* sector, size_t size) {

}

bool read_boot_sector(FileSystemContext&, std::string* error) {

}

BootSector get_boot_sector(FileSystemContext&) {

}

}