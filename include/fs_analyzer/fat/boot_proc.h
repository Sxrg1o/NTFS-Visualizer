#pragma once

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/fat/fat_structures.h"

namespace fat {
    
bool is_fat_boot_sector(const uint8_t* sector, size_t size);
bool read_boot_sector(FileSystemContext&, std::string* error = nullptr);
BootSector get_boot_sector(FileSystemContext&);
bool initialize(FileSystemContext&, std::string* error = nullptr);

}