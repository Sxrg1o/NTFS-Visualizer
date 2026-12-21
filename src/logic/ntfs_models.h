#pragma once

// View models of the NTFS-specific views (MFT, attributes, indexes)

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fs_analyzer/ntfs/ntfs_structures.h"

namespace logic {

struct AttributeSummary {
    std::string type_name;
    uint32_t type_code = 0;
    uint16_t attr_id = 0;
    bool is_non_resident = false;
    uint32_t length = 0;            // Length of the attribute record
    uint8_t name_length = 0;
    uint16_t flags = 0;
    std::string custom_name;
    uint64_t data_size = 0;         // Size of the attribute content
    uint64_t mft_entry = 0;         // Entry that physically stores the attribute
};

struct MFTEntrySummary {
    uint64_t entry_number = 0;
    std::string file_name;
    std::string permissions;
    bool is_directory = false;
    bool is_extension = false;      // Extension record of another (base) entry
    uint64_t base_entry = 0;
    std::vector<AttributeSummary> attributes;
};

struct AttributeField {
    std::string name;
    std::string value;              // Already formatted for display
    uint32_t offset = 0;            // Relative to the start of the attribute content
    uint32_t size = 0;
    std::string description;
    std::string group;              // Block the field belongs to
};

struct AttributeDetail {
    AttributeSummary summary;
    bool structured = false;        // True when `fields` describes the content
    std::vector<AttributeField> fields;
    uint64_t total_size = 0;
};

enum class SpecialDataType {
    NONE,
    DATA_RUNS,
    ATTR_LIST
};

struct AttributeListEntryDetail {
    std::string type_name;
    std::string name;
    uint64_t mft_reference = 0;
    uint16_t sequence = 0;
    uint16_t id = 0;
    uint64_t start_vcn = 0;
};

struct AttributeLayout {
    ntfs::MFTAttrHeader header{};
    uint32_t offset = 0;            // Offset inside the MFT entry
    std::string name;               // Attribute type name
    std::string custom_name;        // Attribute name ($I30, stream name...)
    uint64_t content_size = 0;
    uint16_t content_offset = 0;    // Resident: offset of the content inside the attribute
    uint64_t vcn_start = 0;         // Non-resident fields
    uint64_t vcn_end = 0;
    uint64_t alloc_size = 0;
    uint64_t init_size = 0;
    uint16_t runlist_offset = 0;
    SpecialDataType type = SpecialDataType::NONE;
    std::vector<ntfs::DataRun> data_runs;
    std::vector<AttributeListEntryDetail> attribute_list;
};

struct MFTEntryLayout {
    uint64_t entry_number = 0;
    ntfs::MFTEntryHeader header{};
    uint32_t entry_size = 0;        // Bytes reserved for the record (normally 1024)
    bool fixup_ok = false;
    std::vector<AttributeLayout> attributes;
    uint32_t end_marker_offset = 0; // 0xFFFFFFFF end-of-attributes marker
    uint64_t free_space_size = 0;
};

struct AccountDetail {
    std::string sid;                // "S-1-5-18" may be emtpy
    std::string name;
};

struct AceDetail {
    std::string type;               // "Allow", "Deny"...
    AccountDetail account;
    std::string access;             // Summary: "Read & execute", "Special"...
    std::string rights;             // Every bit of the mask
    std::string flags;              // Inheritance and audit
    std::string applies_to;
    bool inherited = false;
};

struct AclDetail {
    bool present = false;
    std::string note;               // What a missing or empty list means
    std::vector<AceDetail> entries; // In disk order
};

struct SecurityDetail {
    uint32_t security_id = 0;       // 0 if not $Secure
    std::string source;             // Where the descriptor is stored
    std::string control;
    AccountDetail owner;
    AccountDetail group;
    AclDetail dacl;                 // Who can access
    AclDetail sacl;                 // What is audited, and the integrity label
};

struct UsnJournalInfo {
    bool present = false;           // Volume has $Extend/$UsnJrnl
    uint64_t entry_number = 0;
    std::vector<std::pair<std::string, std::string>> details;
    std::vector<std::string> warnings;
    uint64_t data_start = 0;        // First page of $J with data (no sparse)
    uint64_t data_end = 0;
    uint64_t page_count = 0;
};

struct UsnRecordSummary {
    uint64_t offset = 0;            // In $J
    uint64_t usn = 0;
    std::string time;
    std::string name;
    uint64_t file_entry = 0;
    uint16_t file_sequence = 0;
    uint64_t parent_entry = 0;
    uint16_t parent_sequence = 0;
    uint32_t reason = 0;
    std::string reasons;            // "File create, Close"
    std::string attributes;
    bool is_directory = false;
    bool purged = false;            // Before the lowest valid USN
    bool usn_mismatch = false;      // Its USN is not its offset in $J
};

struct UsnJournalPage {
    uint64_t page = 0;
    uint64_t page_count = 0;
    uint64_t start = 0;             // Bytes of $J covered by the page
    uint64_t end = 0;
    std::vector<UsnRecordSummary> records;
};

struct IndexTreeDisplayNode {
    std::string type_name;          // ROOT, NODE, ENTRY
    std::string display_text;
    std::vector<std::pair<std::string, std::string>> details;
    std::string entry_length = "N/A";
    std::string stream_length = "N/A";
    int64_t file_reference = -1;    // MFT entry referenced by a directory entry (-1 if none)
    int64_t security_id = -1;       // $SII/$SDH entry: descriptor it points to (-1 if none)
    IndexTreeDisplayNode* parent = nullptr;
    std::vector<std::unique_ptr<IndexTreeDisplayNode>> children;

    int row() const;
};

} // namespace logic
