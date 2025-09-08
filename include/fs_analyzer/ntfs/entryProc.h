#ifndef ENTRY_PROC_H
#define ENTRY_PROC_H

#include "ntfs_structures.h"
#include "../core/read.h"
#include "../core/context.h"

MFTAttr read_attribute(FileSystemContext&);
MFTEntry read_mft_entry(FileSystemContext&, uint64_t);
std::vector<bool> get_entries_status(FileSystemContext&, uint64_t, uint64_t);
std::pair<std::vector<MFTEntry>, size_t> read_entries(FileSystemContext&, uint64_t, int);

#endif
