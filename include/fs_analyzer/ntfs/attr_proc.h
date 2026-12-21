#pragma once

#include <string>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

#include <memory>

namespace ntfs {

// An attribute together with the MFT entry (base or extension) that stores it
struct LocatedAttr {
    uint64_t entry_number = 0;
    MFTAttr attr;
    std::shared_ptr<const MFTEntry> entry;
};

// One parsed $ATTRIBUTE_LIST item
struct AttrListItem {
    AttrListAttr raw{};
    std::string name;
    uint32_t offset = 0;    // Offset of the item inside the list
};

uint64_t read_var_length_unsigned(const uint8_t*, uint8_t);
int64_t read_var_length_signed(const uint8_t*, uint8_t);
std::vector<DataRun> decode_runlist(const uint8_t* data, size_t size, uint64_t vcn_start);
// First byte at or after `offset` that is not in a sparse run (logical_size if there is none)
uint64_t next_allocated_offset(const DataAttr&, uint64_t offset, uint64_t cluster_size);

MFTAttr* find_attribute(MFTEntry&, uint32_t type);                       // First of a type
MFTAttr* find_attribute(MFTEntry&, uint32_t type, uint16_t attr_id);     // Exact type + id
MFTAttr* find_attr_name(MFTEntry&, uint32_t type, const std::string& name); // "" = unnamed

// Stream description (resident bytes or runlist) of a single attribute record
DataAttr read_data_attribute(FileSystemContext&, const MFTEntry&, const MFTAttr&);
// Same, but following $ATTRIBUTE_LIST so that streams split across several
// MFT entries are merged into a single runlist. `name` "" means unnamed.
DataAttr read_full_data_attribute(FileSystemContext&, MFTEntry&, uint32_t type, const std::string& name, bool* found = nullptr);
// Reads [offset, offset + size) of a stream (sparse runs and bytes past init_size read as 0)
std::vector<uint8_t> read_data_portion(FileSystemContext&, const DataAttr&, uint64_t offset, uint64_t size);

// Every attribute of a file: those of the base entry plus those stored in extension entries
std::vector<LocatedAttr> collect_all_attributes(FileSystemContext&, MFTEntry& base);

// False for object ACEs
bool ace_has_mask_and_sid(uint8_t type);
std::optional<SecurityDescriptor> parse_security_descriptor(const std::vector<uint8_t>&, size_t);
// Get bytes from entry
std::optional<SecurityDescriptor> get_security_descriptor(FileSystemContext&, MFTEntry&);

// Records of $J that start in [offset, offset + size). `offset` must be at the start of a USN page
std::vector<UsnRecord> get_usnjrnl_entries(FileSystemContext&, uint64_t offset, uint64_t size);

std::string get_file_name(FileSystemContext&, MFTEntry&);
std::string get_file_name(FileSystemContext&, const std::vector<LocatedAttr>&);
std::string get_attr_name(FileSystemContext&, uint32_t);
std::string get_file_permissions_string(const MFTEntry&, const StandardInfoAttr&);
std::string get_attr_custom_name(const MFTAttr&);
std::vector<AttrListItem> get_attribute_list_attr(const std::vector<uint8_t>&);

} // namespace ntfs
