#ifndef BOOT_PROC_H
#define BOOT_PROC_H

#include "ntfs_structures.h"
#include "../core/read.h"
#include "../core/context.h"

bool read_boot_sector(FileSystemContext&);
BootSector get_boot_sector(FileSystemContext&);
void get_attr_def_info(FileSystemContext&);
void get_volume_info(FileSystemContext&);
bool initialize(FileSystemContext&);

#endif
