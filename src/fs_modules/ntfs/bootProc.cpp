#include "../../../include/fs_analyzer/ntfs/clusterProc.h"
#include "../../../include/fs_analyzer/core/context.h"
#include "../../../include/fs_analyzer/utils/StructReader.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../../../include/fs_analyzer/ntfs/attrProc.h"

/*****  Reading boot sector  *****/

// Reading boot sector and storing some information in the global image struct
bool read_boot_sector(FileSystemContext& context) {
    BootSector bs = {};
    context.reader->seek(0, false);    // Boot sector always at offset 0 (cluster 0 sector 0)
    if (!StructReader::read(bs, context.reader.get())) {
        std::cerr << "Error reading file/partition" << std::endl;
        return false;
    }

    if(!std::holds_alternative<NTFSImage>(context.metadata)) return false;

    auto &image_meta = std::get<NTFSImage>(context.metadata);
    image_meta.boot_sector_info = bs;

    // Process entry size
    int8_t signed_entry_size = static_cast<int8_t>(bs.entry_size); // Interpret as signed

    uint32_t real_entry_size;
    if (signed_entry_size < 0) {
        real_entry_size = 1 << -signed_entry_size; // 2^(-entry_size) for negative values
    } else {
        real_entry_size = signed_entry_size * image_meta.boot_sector_info.bytes_x_sector
            * image_meta.boot_sector_info.sectors_x_cluster; // entry_size in clusters
    }

    image_meta.entry_size = real_entry_size;

    return true;
}

BootSector get_boot_sector(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    return image_meta.boot_sector_info;
}

// Getting $AttrDef information
void get_attr_def_info(FileSystemContext& context) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    MFTEntry entry = read_mft_entry(context, MDF_ATTRDEF);
    MFTAttr* attr_def_attr = find_attribute(entry, ATTR_DATA, 0);
    DataAttr attr_def_data = read_data_attribute(context, attr_def_attr, MDF_ATTRDEF);
    std::vector<uint8_t> data_portion = read_data_portion(context, attr_def_data, 0, attr_def_data.logical_size, MDF_ATTRDEF);

    std::unordered_map<uint32_t, AttrDefEntry> local_attrTypeNames;

    size_t num_entries = data_portion.size() / sizeof(AttrDefAttr);

    for (size_t i = 0; i < num_entries; i++) {
        AttrDefAttr def;
        size_t offset = i * sizeof(AttrDefAttr);

        if (!StructReader::from_bytes(def, std::vector<uint8_t>(
                data_portion.begin() + offset,
                data_portion.begin() + offset + sizeof(AttrDefAttr)))) {
            std::cerr << "Error reading $AttrDef" << i << std::endl;
            continue;
        }

        // Getting the attribute name
        std::string attrName;
        for (int j = 0; j < 16; j++) {
            char16_t* chars = reinterpret_cast<char16_t*>(&def.name[j]);
            for (int k = 0; k < 4; k++) {
                if (chars[k] == 0) break;
                if (chars[k] <= 127) {
                    attrName.push_back(static_cast<char>(chars[k]));
                }
            }
        }

        while (!attrName.empty() && (attrName.back() == ' ' || attrName.back() == '\0')) {
            attrName.pop_back();
        }

        if (attrName.empty()) continue;

        std::string finalName = attrName;
        if (!finalName.empty() && finalName[0] == '$') {
            finalName = finalName.substr(1);
        }

        AttrDefEntry info;
        info.name = finalName;
        info.flags = def.flags;
        info.min_size = def.min_size;
        info.max_size = def.max_size;

        local_attrTypeNames[def.type] = info;
    }

    image_meta.attribute_definitions = local_attrTypeNames;
}

// Getting $Volume_Information information
void get_volume_info(FileSystemContext& context) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    MFTEntry entry = read_mft_entry(context, MDF_VOL);
    MFTAttr* volume_info_attr = find_attribute(entry, ATTR_VOLUME_INFO, 0);
    DataAttr volume_info_data = read_data_attribute(context, volume_info_attr, MDF_VOL);
    std::vector<uint8_t> data_portion = read_data_portion(context, volume_info_data, 0, volume_info_data.logical_size, MDF_VOL);

    VolumeInfoAttr local_volume_info = {};
    if (!StructReader::from_bytes(local_volume_info, data_portion)) {
        std::cerr << "Error reading Volume_Information structure" << std::endl;
        return;
    }

    image_meta.volume_info = local_volume_info;
}

bool initialize(FileSystemContext& context) {
    if (!read_boot_sector(context)) {
        std::cerr << "Error: Couldn't read Boot Sector." << std::endl;
        return false;
    }
    get_volume_info(context);
    get_attr_def_info(context);
    return true;
}
