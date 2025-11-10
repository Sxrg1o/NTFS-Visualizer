#pragma once

#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/core/read.h"
#include "fs_analyzer/core/context.h"

bool read_boot_sector(FileSystemContext&);
BootSector get_boot_sector(FileSystemContext&);
void get_attr_def_info(FileSystemContext&);
void get_volume_info(FileSystemContext&);
bool initialize(FileSystemContext&);
