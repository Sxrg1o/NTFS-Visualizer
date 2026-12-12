#pragma once

// View models produced by the logic layer and consumed by the GUI.
// They are plain C++ (no Qt) so the logic can be reused and tested on its own.

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fs_analyzer/ntfs/ntfs_structures.h"

namespace logic {

struct BootSectorField {
    std::string description;
    std::string value;
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct BootSectorInfo {
    std::vector<BootSectorField> fields;
    std::vector<uint8_t> raw_bytes;
};

struct DataAreaInfo {
    uint64_t total_clusters = 0;
    uint64_t cluster_size_bytes = 0;
    uint64_t total_size_bytes = 0;
    uint64_t clusters_per_page = 0;
    uint64_t total_pages = 0;
    uint64_t used_clusters = 0;     // Whole volume
    uint64_t free_clusters = 0;
    uint64_t bad_clusters = 0;
};

struct ClusterChunk {
    uint64_t start_cluster_index = 0;
    std::vector<ClusterStatus::Type> statuses;
    uint64_t used_clusters = 0;     // In this page
    uint64_t free_clusters = 0;
    uint64_t bad_clusters = 0;
};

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
    MFTAttrHeader header{};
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
    std::vector<DataRun> data_runs;
    std::vector<AttributeListEntryDetail> attribute_list;
};

struct MFTEntryLayout {
    uint64_t entry_number = 0;
    MFTEntryHeader header{};
    uint32_t entry_size = 0;        // Bytes reserved for the record (normally 1024)
    bool fixup_ok = false;
    std::vector<AttributeLayout> attributes;
    uint32_t end_marker_offset = 0; // 0xFFFFFFFF end-of-attributes marker
    uint64_t free_space_size = 0;
};

struct IndexTreeDisplayNode {
    std::string type_name;          // ROOT, NODE, ENTRY
    std::string display_text;
    std::vector<std::pair<std::string, std::string>> details;
    std::string entry_length = "N/A";
    std::string stream_length = "N/A";
    int64_t file_reference = -1;    // MFT entry referenced by a directory entry (-1 if none)
    IndexTreeDisplayNode* parent = nullptr;
    std::vector<std::unique_ptr<IndexTreeDisplayNode>> children;

    int row() const;
};

} // namespace logic
