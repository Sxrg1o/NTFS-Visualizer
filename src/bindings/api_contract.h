#pragma once
#include "../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include <variant>

struct AttributeSummary {
    uint32_t type_code;
    uint16_t attr_id;
    bool is_non_resident;
    std::string type_name;
    std::string custom_name;
};

struct MFTEntrySummary {
    uint64_t entry_number;
    std::string file_name;
    std::string permissions_string;
    uint64_t data_size;
    std::vector<AttributeSummary> attributes;
};

struct AttributeDataRuns {
    uint32_t type_code;
    uint64_t attr_id;
    std::vector<DataRun> runs;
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
    std::variant<std::monostate, std::vector<DataRun>, std::vector<AttributeListEntry>> special_data;
};

struct MFTEntryLayout {
    MFTEntryHeader header;
    std::vector<AttributeLayout> attributes;
    uint64_t free_space_size;
};
