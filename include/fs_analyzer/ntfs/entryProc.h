#pragma once

#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/core/read.h"
#include "fs_analyzer/core/context.h"

MFTAttr read_attribute(FileSystemContext&);
MFTEntry read_mft_entry(FileSystemContext&, uint64_t);
std::vector<bool> get_entries_status(FileSystemContext&, uint64_t, uint64_t);
std::pair<std::vector<MFTEntry>, size_t> read_entries(FileSystemContext&, uint64_t, int);
