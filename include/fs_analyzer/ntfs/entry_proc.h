#pragma once

#include <utility>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

namespace ntfs {

// Applies the update sequence array (fixups) of an MFT/INDX record in place.
// Returns false if the record is malformed or a sector does not carry the
// expected sequence number (torn write / corruption).
bool apply_fixup(std::vector<uint8_t>& record, uint16_t usa_offset, uint16_t usa_count);

// Byte offset of an MFT entry relative to the start of $MFT:$DATA
uint64_t mft_entry_offset(const NTFSImage&, uint64_t number);
// Number of entries that fit in $MFT:$DATA
uint64_t mft_entry_count(FileSystemContext&);

// Parses an MFT record already in memory (fixups applied)
MFTEntry parse_mft_entry(std::vector<uint8_t> raw, uint64_t number);
// Reads an MFT entry by its number, following the $MFT runlist
MFTEntry read_mft_entry(FileSystemContext&, uint64_t number);

// Allocation status of `count` entries starting at `start` ($MFT:$BITMAP)
std::vector<bool> get_entries_status(FileSystemContext&, uint64_t start, uint64_t count);
// Reads up to `count` allocated entries starting at `start`.
// Returns the entries and how many slots were examined.
std::pair<std::vector<MFTEntry>, size_t> read_entries(FileSystemContext&, uint64_t start, int count);

} // namespace ntfs
