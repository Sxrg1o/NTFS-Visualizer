#include <vector>
#include <cstdint>
#include <algorithm>

#include "../../../include/fs_analyzer/ntfs/attrProc.h"
#include "../../../include/fs_analyzer/utils/StructReader.h"
#include "../../../include/fs_analyzer/core/read.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../../../include/fs_analyzer/ntfs/entryProc.h"

// Mapping of DOS permissions to their descriptions
std::unordered_map<uint32_t, std::string> dosPermFlags = {
    {STDINF_READONLY, "Read-only"},
    {STDINF_HIDDEN, "Hidden"},
    {STDINF_SYSTEM, "System"},
    {STDINF_ARCHIVE, "Archive"},
    {STDINF_DEVICE, "Device"},
    {STDINF_NORMAL, "Normal"},
    {STDINF_TEMPORARY, "Temporary"},
    {STDINF_SPARSE_FILE, "Sparse"},
    {STDINF_REPARSE_POINT, "Reparse"},
    {STDINF_COMPRESSED, "Compressed"},
    {STDINF_OFFLINE, "Offline"},
    {STDINF_NOT_CONTENT_INDEXED, "Not indexed"},
    {STDINF_ENCRYPTED, "Encrypted"}
};


// Reading a variable-length number from a byte array
uint64_t read_var_length_number(const uint8_t* data, uint8_t size) {
    uint64_t result = 0;
    for (int i = size - 1; i >= 0; i--) {
        result = (result << 8) | data[i];
    }
    if (size > 0 && (data[size - 1] & 0x80)) {
        for (size_t i = size; i < 8; i++) {
            result |= (0xFFULL << (i * 8));
        }
    }
    return result;
}

// Finding an attribute in an MFT entry
MFTAttr* find_attribute(MFTEntry &entry, uint32_t type, uint32_t data_stream) {
    if (data_stream == 0) {
        // If not searching for a specific data stream, find the first attribute with the specified type
        for (auto &attr : entry.attrs) {
            if (attr.header.type == type) {
                return &attr;
            }
        }
        return nullptr;
    }
    // Find the attribute with the specified type and data stream
    for (auto &attr : entry.attrs) {
        if (attr.header.type == type) {
            if (attr.header.attr_id == data_stream) {
                return &attr;
            }
        }
    }

    return nullptr;
}

// Getting information about an attribute (resident or non-resident -> runs, offsets, etc.)
DataAttr read_data_attribute(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    DataAttr result;
    uint64_t entry_offset = image_meta.boot_sector_info.cluster_MFT_start *
        image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size;
    result.is_resident = attr->header.resident_flag == ATTR_RESIDENT;

    if (result.is_resident) {
        // If the attribute is resident, read the data directly
        const auto& res_data = attr->content.resident_attr;
        result.logical_size = res_data.size;
        result.resident_offset = attr->offset + res_data.offset;
    } else {
        // If the attribute is non-resident, read the runs
        const auto& non_res_data = attr->content.non_resident_attr;
        result.logical_size = non_res_data.actual_size;

        context.reader->seek(entry_offset + attr->offset + non_res_data.offset, false);

        uint64_t absolute_cluster_offset = 0;
        uint64_t total_clusters = (non_res_data.VCN_end - non_res_data.VCN_start + 1);  // Number of clusters to read
        uint64_t clusters_read = 0;

        while (clusters_read < total_clusters) {
            uint8_t header;
            context.reader->read(&header, sizeof(uint8_t));

            if (header == 0) break;

            // First byte of the run contains the offset length (4 bits) and the length length (4 bits) in bytes
            uint8_t offset_length = (header & 0xF0) >> 4;
            uint8_t length_length = header & 0x0F;

            DataRun run;

            std::vector<uint8_t> length_bytes(length_length);
            context.reader->read(length_bytes.data(), length_length);
            run.cluster_count = read_var_length_number(length_bytes.data(), length_length);

            if (clusters_read + run.cluster_count > total_clusters) {
                run.cluster_count = total_clusters - clusters_read;
            }

            if (offset_length > 0) {
                std::vector<uint8_t> offset_bytes(offset_length);
                context.reader->read(offset_bytes.data(), offset_length);
                int64_t relative_offset = read_var_length_number(offset_bytes.data(), offset_length);
                absolute_cluster_offset += relative_offset;
                run.cluster_offset = absolute_cluster_offset;
                run.is_sparse = false;
            } else {
                run.cluster_offset = 0;
                run.is_sparse = true;
            }

            result.runs.push_back(run);
            clusters_read += run.cluster_count;
        }
    }

    return result;
}

// Reading a portion of data from an attribute
std::vector<uint8_t> read_data_portion(FileSystemContext& context, const DataAttr& attr, uint64_t offset, uint64_t size, uint64_t entry_number) {
    std::vector<uint8_t> result;
    auto &image_meta = std::get<NTFSImage>(context.metadata);

    uint64_t real_size = size;
    if(offset + real_size > attr.logical_size) {
        real_size = attr.logical_size - offset;
    }

    result.resize(real_size);
    uint64_t entry_offset = image_meta.boot_sector_info.cluster_MFT_start *
        image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size;

    if (attr.is_resident) {
        // If the attribute is resident, read the data directly from the MFT entry
        context.reader->seek(entry_offset + attr.resident_offset + offset, false);
        context.reader->read(result.data(), real_size);
    } else {
        // If the attribute is non-resident, read the data from the clusters in the run list
        uint64_t bytes_per_cluster = image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster;
        uint64_t start_cluster = offset / bytes_per_cluster;

        uint64_t current_cluster = 0;
        uint64_t bytes_read = 0;

        for (const auto& run : attr.runs) {
            if (current_cluster + run.cluster_count > start_cluster) {
                uint64_t cluster_offset = start_cluster - current_cluster;
                uint64_t run_offset = cluster_offset * bytes_per_cluster;
                uint64_t data_offset = offset - (start_cluster * bytes_per_cluster);

                uint64_t available_bytes = run.cluster_count * bytes_per_cluster - run_offset;
                uint64_t bytes_to_read = std::min(real_size - bytes_read, available_bytes);

                if (!run.is_sparse) {
                    uint64_t base_offset = run.cluster_offset * bytes_per_cluster + run_offset;
                    context.reader->seek(base_offset + data_offset, false);
                    context.reader->read(result.data() + bytes_read, bytes_to_read);
                } else {
                    std::fill_n(result.data() + bytes_read, bytes_to_read, 0);      // If sparse, fill with 0s
                }

                bytes_read += bytes_to_read;
                if (bytes_read >= real_size) break;
            }
            current_cluster += run.cluster_count;
        }
    }

    return result;
}

// Getting the name of a file from an MFT entry using $FILE_NAME attribute
std::string get_file_name(FileSystemContext& context, MFTEntry entry) {
    MFTAttr* filename_attr = find_attribute(entry, ATTR_FILENAME, 0);
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    if (!filename_attr) {
        return "";
    }

    uint64_t name_offset = 0;

    if (filename_attr->header.resident_flag == ATTR_RESIDENT) {
        name_offset = filename_attr->offset + filename_attr->content.resident_attr.offset;
        FileNameAttr file_name_struct;

        context.reader->seek(image_meta.boot_sector_info.cluster_MFT_start * image_meta.boot_sector_info.bytes_x_sector *
                            image_meta.boot_sector_info.sectors_x_cluster + entry.number * image_meta.entry_size + name_offset, false);

        if (!StructReader::read(file_name_struct, context.reader.get())) {
            return "";
        }

        std::vector<uint16_t> name_buffer(file_name_struct.name_length);
        context.reader->read(reinterpret_cast<uint8_t*>(name_buffer.data()),
                          file_name_struct.name_length * sizeof(uint16_t));

        std::string file_name;
        for (uint16_t unicode_char : name_buffer) {
            if (unicode_char < 128) {
                file_name += static_cast<char>(unicode_char);
            } else {
                file_name += '?';
            }
        }

        return file_name;
    }

    return "";
}

/*** Processing specific attributes ***/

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

// Getting the name of an attribute based on its type
std::string get_attr_name(FileSystemContext& context, uint32_t type) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    auto it = image_meta.attribute_definitions.find(type);
    if (it != image_meta.attribute_definitions.end()) {
        return it->second.name;
    }
    std::stringstream ss;
    ss << "0x" << std::hex << std::uppercase << type;
    return ss.str();
}

// Getting a string with the file permissions based on the DOS permissions
std::string get_file_permissions_string(uint32_t perms) {
    std::string result;
    for (const auto& [flag, name] : dosPermFlags) {
        if (perms & flag) {
            if (!result.empty()) result += " ";
            result += name;
        }
    }
    return result.empty() ? "None" : result;
}

// Processing $STANDARD_INFORMATION attribute
StandardInfoAttr get_stdinf_data(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    DataAttr data = read_data_attribute(context, attr, 0);
    auto bytes = read_data_portion(context, data, 0, data.logical_size, entry_number);

    StandardInfoAttr result;
    if(!StructReader::from_bytes(result, bytes)) {
        std::cerr << "Error reading vector of bytes" << std::endl;
        return {};
    }

    return result;
}

// Get attribute custom name
std::string get_attr_custom_name(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    int name_offset = attr->header.name_off;
    int name_length = attr->header.name_length;
    if (name_length == 0) return "";

    uint64_t offset = image_meta.boot_sector_info.cluster_MFT_start * image_meta.boot_sector_info.bytes_x_sector *
        image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size + attr->offset + name_offset;
    context.reader->seek(offset, false);

    std::string name;
    for (int i = 0; i < name_length*2; i++) {
        uint8_t c;
        context.reader->read(&c, sizeof(uint8_t));
        if(c == 0) continue;
        name.push_back(c);
    }

    return name;
}

/* Processing Indexes */

// Get $INDEX_ROOT header
IdxRootHead read_index_root_header(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    IdxRootHead result;
    auto &image_meta = std::get<NTFSImage>(context.metadata);

    if (attr->header.type != ATTR_INDEX_ROOT || attr->header.resident_flag != ATTR_RESIDENT) {
        std::cerr << "Invalid attribute for read_index_root" << std::endl;
        return {};
    }

    uint64_t entry_offset = image_meta.boot_sector_info.cluster_MFT_start * image_meta.boot_sector_info.bytes_x_sector *
        image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size;
    uint64_t attr_offset = entry_offset + attr->offset + attr->content.resident_attr.offset;

    context.reader->seek(attr_offset, false);

    if (!StructReader::read(result, context.reader.get())) {
        std::cerr << "Error reading $INDEX_ROOT" << std::endl;
        return {};
    }

    return result;
}

// Process index node header
IdxNodeHead get_index_node_header(FileSystemContext& context) {
    // Strictly after processing the index root header or the index record header
    IdxNodeHead header;
    if(!StructReader::read(header, context.reader.get())) {
        std::cerr << "Error reading Index Node Header" << std::endl;
        return {};
    }

    return header;
}

// Process index entry header
IdxEntryHead get_index_entry_header(FileSystemContext& context) {
    // Strictly after process the index node header
    IdxEntryHead header;
    if(!StructReader::read(header, context.reader.get())) {
        std::cerr << "Error reading Index Entry Header" << std::endl;
        return {};
    }

    return header;
}

// Get an entry from an index node
IdxEntry get_index_entry(FileSystemContext& context, bool is_root) {
    // Strictly after processing the index node header, we should have the offset
    IdxEntry entry;
    IdxEntryHead head = get_index_entry_header(context);
    uint64_t remaining = head.length_entry - head.length_stream - sizeof(IdxEntryHead);

    // Process the index entry content depending on its type
    std::vector<uint8_t> content;
    std::vector<uint8_t> vcn;
    content.resize(head.length_stream);
    vcn.resize(sizeof(uint64_t));

    if(head.length_stream > 0) {
        context.reader->read(content.data(), head.length_stream);
    }
    if(head.flags & IDX_SUBNODE) {
        context.reader->read(vcn.data(), sizeof(uint64_t));
        entry.child_vcn = *reinterpret_cast<uint64_t*>(vcn.data());
        remaining -= sizeof(uint64_t);
    }

    entry.head = head;
    entry.content = content;
    entry.child = nullptr;

    // We need to read the remaining
    if(remaining > 0) {
        std::vector<uint8_t> remaining_content;
        remaining_content.resize(remaining);
        context.reader->read(remaining_content.data(), remaining);
    }

    if(!is_root) {
        if(head.flags & IDX_SUBNODE) {        // If it has child, we must read it
            entry.child = std::make_shared<IdxNode>(get_index_node(context, is_root));
        }
    }

    return entry;
}

// Process an index node an get its entries
IdxNode get_index_node(FileSystemContext& context, bool is_root) {
    IdxNode node;
    IdxNodeHead header = get_index_node_header(context);
    uint64_t offset = header.start_off - sizeof(IdxNodeHead);
    node.head = header;
    context.reader->seek(offset, true);
    // Get entries from the node
    while(true) {
        IdxEntry entry = get_index_entry(context, is_root);
        node.entries.push_back(entry);
        if(entry.head.flags & IDX_LAST || entry.head.length_stream == 0) break;      // It will still read the last entry (generally empty)
    }
    return node;
}

// Process an index record given its VCN
IdxRecord get_index_record(FileSystemContext& context, MFTAttr *attr, uint64_t entry_number, uint64_t vcn) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    // $INDEX_ALLOCATION is always non-resident
    IdxRecord record;
    IdxRecordHead head;
    DataAttr index_alloc_data = read_data_attribute(context, attr, entry_number);

    // Read starting from VCN and just read the head
    std::vector<uint8_t> data_portion = read_data_portion(context, index_alloc_data,
        vcn * image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster, sizeof(IdxRecordHead), entry_number);

    if(!StructReader::from_bytes(head, data_portion)) {
        std::cerr << "Error reading $INDEX_ALLOCATION record" << std::endl;
        return record;
    }

    record.head = head;

    // Now we can read the node
    IdxNode node = get_index_node(context, false);
    record.node = node;

    return record;
}

/*Change to attribute name instead of attr_id
    $I30 Filenames
    $SDH Security Descriptors
    $SII Security IDs
    $O from $ObjId Object IDs
    $O from $Quota Owner IDS
    $Q from $Quota Quotas
    $R Reparse Points
*/

// Finding an attribute in an MFT entry given its name
MFTAttr* find_attr_name(FileSystemContext& context, MFTEntry &entry, uint32_t type, std::string name) {
    if (name == "") {
        // If not searching for a specific name, find the first attribute with the specified type
        for (auto &attr : entry.attrs) {
            if (attr.header.type == type) {
                return &attr;
            }
        }
        return nullptr;
    }
    // Find the attribute with the specified type and name
    for (auto &attr : entry.attrs) {
        if (attr.header.type == type) {
            if (get_attr_custom_name(context, &attr, entry.number) == name) {
                return &attr;
            }
        }
    }

    return nullptr;
}

// Process a generic index given its entry number and its attribute id (specially for $Quota file)
IdxRoot get_index(FileSystemContext& context, uint64_t entry_number, std::string name) {
    IdxRoot root;

    MFTEntry entry = read_mft_entry(context, entry_number);

    MFTAttr *index_root_attr = find_attr_name(context, entry, ATTR_INDEX_ROOT, name);

    std::string file_name = get_file_name(context, entry);       // We need this to differentiate $Quota $O and $ObjId $O indexes
    IdxRootHead root_head = read_index_root_header(context, index_root_attr, entry_number);

    root.head = root_head;

    // First get the index root node,
    IdxNode node = get_index_node(context, true);
    root.node = node;

    // Now we need to examine $INDEX_ALLOCATION nodes/records if it exists
    MFTAttr *index_alloc_attr = find_attr_name(context, entry, ATTR_INDEX_ALLOCATION, name);

    std::vector<std::shared_ptr<IdxNode>> owned_nodes;

    if(index_alloc_attr != nullptr) {
        // We have to check the child nodes of the $INDEX_ROOT node
        for(IdxEntry &entry : root.node.entries) {
            if(entry.head.flags & IDX_SUBNODE) {
                // We have a child node, so we need to read it
                IdxRecord record = get_index_record(context, index_alloc_attr, entry_number, entry.child_vcn);
                IdxNode node = record.node;

                auto node_ptr = std::make_shared<IdxNode>(node);
                entry.child = node_ptr;
                owned_nodes.push_back(node_ptr);
            }
        }
    }

    return root;
}
