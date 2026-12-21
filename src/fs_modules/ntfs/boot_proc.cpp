#include "fs_analyzer/ntfs/boot_proc.h"

#include <cstddef>
#include <cstring>
#include <iostream>

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/ntfs/attr_proc.h"
#include "fs_analyzer/ntfs/entry_proc.h"
#include "fs_analyzer/ntfs/idx_proc.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/utils/bits.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/error.h"
#include "fs_analyzer/utils/struct_reader.h"

namespace ntfs {

namespace {

// Fallback names used when $AttrDef cannot be read
const std::unordered_map<uint32_t, const char*> kDefaultAttrNames = {
    {ATTR_STDINF, "STANDARD_INFORMATION"}, {ATTR_ATTR_LIST, "ATTRIBUTE_LIST"},
    {ATTR_FILENAME, "FILE_NAME"}, {ATTR_OBJECTID, "OBJECT_ID"},
    {ATTR_SECURITY_DESC, "SECURITY_DESCRIPTOR"}, {ATTR_VOLUME_NAME, "VOLUME_NAME"},
    {ATTR_VOLUME_INFO, "VOLUME_INFORMATION"}, {ATTR_DATA, "DATA"},
    {ATTR_INDEX_ROOT, "INDEX_ROOT"}, {ATTR_INDEX_ALLOCATION, "INDEX_ALLOCATION"},
    {ATTR_BITMAP, "BITMAP"}, {ATTR_REPARSE_POINT, "REPARSE_POINT"},
    {ATTR_EA_INFORMATION, "EA_INFORMATION"}, {ATTR_EA, "EA"},
    {ATTR_PROPERTY_SET, "PROPERTY_SET"}, {ATTR_LOGGED_UTILITY_STREAM, "LOGGED_UTILITY_STREAM"},
};

} // namespace

/*****  Reading boot sector  *****/

uint32_t decode_sectors_per_cluster(uint8_t raw_value) {
    if (raw_value <= 0x80) return raw_value;
    const int shift = 256 - raw_value;
    return shift < 31 ? (1u << shift) : 0;
}

uint32_t decode_record_size(uint8_t raw_value, uint64_t cluster_size) {
    int8_t signed_value = static_cast<int8_t>(raw_value); // Interpret as signed
    if (signed_value < 0) {
        const int shift = -signed_value;
        return shift < 31 ? (1u << shift) : 0;            // 2^(-value) bytes
    }
    return static_cast<uint32_t>(signed_value * cluster_size); // Value in clusters
}

// Reading boot sector and storing some information in the global image struct
bool is_ntfs_boot_sector(const uint8_t* sector, size_t size) {
    uint64_t oem_name = 0;
    if (size < offsetof(BootSector, oem_name) + sizeof(oem_name)) return false;
    std::memcpy(&oem_name, sector + offsetof(BootSector, oem_name), sizeof(oem_name));
    return oem_name == NTFS_MAGIC;
}

bool read_boot_sector(FileSystemContext& context, std::string* error) {
    BootSector bs = {};
    // Boot sector always at offset 0 (cluster 0 sector 0)
    if (!StructReader::read_at(bs, context.reader.get(), 0)) {
        utils::set_error(error, "Could not read the boot sector", "NTFS");
        return false;
    }

    if (!std::holds_alternative<NTFSImage>(context.metadata)) return false;
    auto& image_meta = std::get<NTFSImage>(context.metadata);

    if (bs.oem_name != NTFS_MAGIC) {
        utils::set_error(error, "OEM ID is not \"NTFS    \"", "NTFS");
        return false;
    }
    if (bs.signature != BS_MAGIC) {
        utils::set_error(error, "Boot sector signature 0xAA55 not found", "NTFS");
        return false;
    }
    if (!utils::is_power_of_two(bs.bytes_x_sector) || bs.bytes_x_sector < 256 || bs.bytes_x_sector > 4096) {
        utils::set_error(error, "Invalid bytes per sector: " + std::to_string(bs.bytes_x_sector), "NTFS");
        return false;
    }

    const uint32_t sectors_x_cluster = decode_sectors_per_cluster(bs.sectors_x_cluster);
    if (!utils::is_power_of_two(sectors_x_cluster)) {
        utils::set_error(error, "Invalid sectors per cluster: " + std::to_string(bs.sectors_x_cluster), "NTFS");
        return false;
    }

    image_meta.boot_sector_info = bs;
    image_meta.cluster_size = static_cast<uint64_t>(bs.bytes_x_sector) * sectors_x_cluster;
    image_meta.total_clusters = bs.sectors_x_volume / sectors_x_cluster;
    image_meta.entry_size = decode_record_size(bs.entry_size, image_meta.cluster_size);
    image_meta.index_record_size = decode_record_size(bs.index_size, image_meta.cluster_size);

    if (image_meta.entry_size < 256 || image_meta.entry_size > 65536 || !utils::is_power_of_two(image_meta.entry_size)) {
        utils::set_error(error, "Invalid MFT entry size: " + std::to_string(image_meta.entry_size), "NTFS");
        return false;
    }
    if (bs.cluster_MFT_start >= image_meta.total_clusters) {
        utils::set_error(error, "MFT start cluster is outside of the volume", "NTFS");
        return false;
    }

    return true;
}

BootSector get_boot_sector(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    return image_meta.boot_sector_info;
}

// Loads $MFT:$DATA and $MFT:$BITMAP. Entry 0 is read from the start of the MFT
// (always contiguous there); its runlist then tells where every other entry lives.
static bool load_mft(FileSystemContext& context, std::string* error) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    image_meta.mft_loaded = false;

    MFTEntry mft_entry = read_mft_entry(context, MDF_MFT);
    if (!mft_entry.valid) {
        utils::set_error(error, "MFT entry 0 ($MFT) has no valid FILE signature", "NTFS");
        return false;
    }

    // First pass: runlist of entry 0 only, enough to reach the extension
    // entries referenced by $ATTRIBUTE_LIST (they live in the first extent)
    MFTAttr* data = find_attr_name(mft_entry, ATTR_DATA, "");
    if (!data || data->header.resident_flag == ATTR_RESIDENT) {
        utils::set_error(error, "$MFT has no non-resident $DATA attribute", "NTFS");
        return false;
    }
    image_meta.mft_data = read_data_attribute(context, mft_entry, *data);
    image_meta.mft_loaded = true;

    // Second pass: complete runlist (fragmented MFT with $ATTRIBUTE_LIST)
    bool found = false;
    DataAttr full = read_full_data_attribute(context, mft_entry, ATTR_DATA, "", &found);
    if (found && !full.runs.empty()) image_meta.mft_data = full;

    image_meta.mft_bitmap = read_full_data_attribute(context, mft_entry, ATTR_BITMAP, "", &found);
    if (!found) {
        utils::set_error(error, "$MFT has no $BITMAP attribute", "NTFS");
        return false;
    }
    return true;
}

// Getting $AttrDef information
void get_attr_def_info(FileSystemContext& context) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    std::unordered_map<uint32_t, AttrDefEntry> definitions;
    for (const auto& [type, name] : kDefaultAttrNames) {
        definitions[type] = AttrDefEntry{name, 0, 0, 0};
    }

    MFTEntry entry = read_mft_entry(context, MDF_ATTRDEF);
    bool found = false;
    DataAttr attr_def_data = read_full_data_attribute(context, entry, ATTR_DATA, "", &found);
    if (found) {
        std::vector<uint8_t> data = read_data_portion(context, attr_def_data, 0, attr_def_data.logical_size);
        const size_t num_entries = data.size() / sizeof(AttrDefAttr);

        for (size_t i = 0; i < num_entries; i++) {
            AttrDefAttr def;
            if (!StructReader::from_bytes(def, data, i * sizeof(AttrDefAttr))) break;
            if (def.type == 0) break;   // End of the table

            std::string attr_name = utils::utf16le_to_utf8(reinterpret_cast<const uint8_t*>(def.name), sizeof(def.name));
            while (!attr_name.empty() && (attr_name.back() == ' ' || attr_name.back() == '\0')) {
                attr_name.pop_back();
            }
            if (attr_name.empty()) continue;
            if (attr_name[0] == '$') attr_name = attr_name.substr(1);

            definitions[def.type] = AttrDefEntry{attr_name, def.flags, def.min_size, def.max_size};
        }
    } else {
        std::cerr << "[NTFS] $AttrDef could not be read, using default attribute names" << std::endl;
    }

    image_meta.attribute_definitions = std::move(definitions);
}

// Getting $VOLUME_INFORMATION and $VOLUME_NAME
void get_volume_info(FileSystemContext& context) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    MFTEntry entry = read_mft_entry(context, MDF_VOL);

    if (MFTAttr* info_attr = find_attribute(entry, ATTR_VOLUME_INFO)) {
        DataAttr info = read_data_attribute(context, entry, *info_attr);
        std::vector<uint8_t> bytes = read_data_portion(context, info, 0, info.logical_size);
        VolumeInfoAttr volume_info = {};
        if (StructReader::from_bytes(volume_info, bytes)) {
            image_meta.volume_info = volume_info;
        } else {
            std::cerr << "[NTFS] Error reading $VOLUME_INFORMATION" << std::endl;
        }
    }

    if (MFTAttr* name_attr = find_attribute(entry, ATTR_VOLUME_NAME)) {
        DataAttr name = read_data_attribute(context, entry, *name_attr);
        std::vector<uint8_t> bytes = read_data_portion(context, name, 0, name.logical_size);
        image_meta.volume_name = utils::utf16le_to_utf8(bytes.data(), bytes.size());
    }
}

// $Bitmap stream and the bad clusters listed in $BadClus:$Bad
static void load_cluster_maps(FileSystemContext& context) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);

    MFTEntry bitmap_entry = read_mft_entry(context, MDF_BITMAP);
    image_meta.volume_bitmap = read_full_data_attribute(context, bitmap_entry, ATTR_DATA, "");

    image_meta.bad_cluster_runs.clear();
    MFTEntry bad_entry = read_mft_entry(context, MDF_BADCL);
    bool found = false;
    DataAttr bad = read_full_data_attribute(context, bad_entry, ATTR_DATA, "$Bad", &found);
    if (found) {
        // $Bad is a sparse stream as big as the volume: only real runs are bad clusters
        for (const DataRun& run : bad.runs) {
            if (!run.is_sparse && run.cluster_count > 0) image_meta.bad_cluster_runs.push_back(run);
        }
    }
}

static void collect_security_index(const IdxNode& node, std::unordered_map<uint32_t, SDSEntryHead>& index) {
    for (const IdxEntry& entry : node.entries) {
        SDSEntryHead location;
        if (StructReader::from_bytes(location, entry.data)) index[location.sec_id] = location;
        if (entry.child) collect_security_index(*entry.child, index);
    }
}

static void load_secure(FileSystemContext& context) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);

    MFTEntry secure_entry = read_mft_entry(context, MDF_SECURE);
    image_meta.security_descriptors = read_full_data_attribute(context, secure_entry, ATTR_DATA, "$SDS");

    image_meta.security_tree.clear();
    const IdxRoot sii = get_index(context, MDF_SECURE, "$SII");
    if (sii.found) collect_security_index(sii.node, image_meta.security_tree);
}

static void load_journal(FileSystemContext& context) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    image_meta.usn_journal_entry = 0;
    image_meta.j_usnjrnl = {};
    image_meta.usn_max = {};

    const IdxRoot extend = get_index(context, MDF_EXTEND, "$I30");
    const std::optional<uint64_t> number = find_in_index(extend, "$UsnJrnl");
    if (!number) return;
    MFTEntry journal = read_mft_entry(context, *number);
    if (!journal.valid) return;

    image_meta.usn_journal_entry = *number;
    image_meta.j_usnjrnl = read_full_data_attribute(context, journal, ATTR_DATA, "$J");
    const DataAttr max = read_full_data_attribute(context, journal, ATTR_DATA, "$Max");
    StructReader::from_bytes(image_meta.usn_max, read_data_portion(context, max, 0, sizeof(UsnMax)));
}

bool initialize(FileSystemContext& context, std::string* error) {
    if (!read_boot_sector(context, error)) return false;
    if (!load_mft(context, error)) return false;
    get_volume_info(context);
    get_attr_def_info(context);
    load_cluster_maps(context);
    load_secure(context);
    load_journal(context);
    return true;
}

} // namespace ntfs
