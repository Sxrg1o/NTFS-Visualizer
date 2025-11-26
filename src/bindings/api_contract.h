#pragma once
#include "fs_analyzer/ntfs/ntfs_structures.h"
#include <variant>

enum class SpecialDataType {
    NONE,
    DATA_RUNS,
    ATTR_LIST
};

struct AttributeSummary {
    uint32_t type_code;
    uint16_t attr_id;
    bool is_non_resident;
    std::string type_name;
    uint32_t length;
    uint8_t name_length;
    uint16_t flags;
    std::string custom_name;
    uint64_t data_size;
};

struct MFTEntrySummary {
    uint64_t entry_number;
    std::string file_name;
    std::string permissions_string;
    uint64_t data_size;
    std::vector<AttributeSummary> attributes;
};

struct AttributeListEntry {
    uint32_t type;
    uint64_t mft_reference;
    uint16_t id;
    std::string name;
};

struct AttributeLayout {
    MFTAttrHeader header;
    std::string name;
    std::string custom_name = "";
    SpecialDataType type = SpecialDataType::NONE;
    std::vector<DataRun> data_runs;
    std::vector<AttributeListEntry> attribute_list;
};

struct MFTEntryLayout {
    MFTEntryHeader header;
    std::vector<AttributeLayout> attributes;
    uint64_t free_space_size;
};

using AttrValue = std::variant<uint64_t, uint32_t, uint16_t, uint8_t, std::string>;

struct AttributeField {
    std::string name;
    AttrValue value;
    uint32_t offset;
    uint32_t size;
    std::string description;
};
