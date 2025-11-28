#pragma once

#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/core/read.h"
#include "fs_analyzer/ntfs/entryProc.h"
#include "fs_analyzer/ntfs/clusterProc.h"

IdxRootHead read_index_root_header(FileSystemContext&, MFTAttr*, uint64_t);
IdxNodeHead get_index_node_header(FileSystemContext&);
IdxEntryHead get_index_entry_header(FileSystemContext&);
IdxEntry get_index_entry(FileSystemContext&, bool, std::string);
IdxNode get_index_node(FileSystemContext&, bool, std::string, std::vector<uint8_t>*, uint64_t);
IdxRecord get_index_record(FileSystemContext&, MFTAttr*, uint64_t, uint64_t, std::string);
IdxRoot get_index(FileSystemContext&, uint64_t, std::string);
std::string get_file_name_from_idxentry(const std::vector<uint8_t>&);
