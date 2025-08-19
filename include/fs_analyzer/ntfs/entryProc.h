#ifndef ENTRY_PROC_H
#define ENTRY_PROC_H

// #include <pybind11/pybind11.h>

#include "ntfs_structures.h"
#include "../core/read.h"
#include "../core/context.h"

//namespace py = pybind11;

MFTAttr read_attribute(FileSystemContext&);
MFTEntry read_mft_entry(FileSystemContext&, uint64_t);
std::vector<bool> get_entries_status(FileSystemContext&, uint64_t, uint64_t);
std::vector<MFTEntry> read_entries(FileSystemContext&, uint64_t, int);

#endif
