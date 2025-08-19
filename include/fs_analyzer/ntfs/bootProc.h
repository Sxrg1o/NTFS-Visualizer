#ifndef BOOT_PROC_H
#define BOOT_PROC_H

//#include <pybind11/pybind11.h>

#include "ntfs_structures.h"
#include "../core/read.h"
#include "../core/context.h"

//namespace py = pybind11;

bool read_boot_sector(FileSystemContext&);
//py::dict boot_sector_dict(FileSystemContext&);
std::string boot_sector_hex(FileSystemContext&);
void get_attr_def_info(FileSystemContext&);
void get_volume_info(FileSystemContext&);

#endif
