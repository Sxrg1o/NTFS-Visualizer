#pragma once

#include <string>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

namespace ntfs {

// Parses the node that starts at `node_offset` of `buffer` (an $INDEX_ROOT value or an INDX record)
IdxNode parse_index_node(const std::vector<uint8_t>& buffer, size_t node_offset, bool is_directory);
// Reads the INDX record at `vcn` of an $INDEX_ALLOCATION stream
IdxRecord get_index_record(FileSystemContext&, const DataAttr& index_alloc, uint64_t vcn,
                           uint32_t record_size, bool is_directory);
// Builds the full B-tree of the index called `name` ("$I30", "$SDH", ...) of an MFT entry.
// An empty name selects the first $INDEX_ROOT of the entry.
IdxRoot get_index(FileSystemContext&, uint64_t entry_number, const std::string& name);
std::optional<uint64_t> find_in_index(const IdxRoot&, const std::string&);
std::string get_file_name_from_idxentry(const std::vector<uint8_t>&);

} // namespace ntfs
