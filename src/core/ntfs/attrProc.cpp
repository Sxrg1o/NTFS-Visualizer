#include "../../include/attrProc.h"
#include "../../include/structReader.h"
#include "../../include/read.h"
#include "../../include/data_structures.h"
#include "../../include/entryProc.h"
#include "../../include/HexPrinter.h"
#include <vector>
#include <cstdint>
#include <algorithm>

// Store attribute names and types found in $AttrDef file
std::unordered_map<uint32_t, attrDefEntry> attrTypeNames = {};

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

// Volume information structure
volumeInfo volume_information = {};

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
mftAttr* find_attribute(mftEntry &entry, uint32_t type, uint32_t data_stream) {      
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
dataAttr read_data_attribute(const std::unique_ptr<Reader>& reader, mftAttr* attr, uint64_t entry_number) {
    dataAttr result;
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * image.entry_size;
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
        
        reader->seek(entry_offset + attr->offset + non_res_data.offset, false);
        
        uint64_t absolute_cluster_offset = 0;
        uint64_t total_clusters = (non_res_data.VCN_end - non_res_data.VCN_start + 1);  // Number of clusters to read
        uint64_t clusters_read = 0;

        while (clusters_read < total_clusters) {
            uint8_t header;
            reader->read(&header, sizeof(uint8_t));
            
            if (header == 0) break;

            // First byte of the run contains the offset length (4 bits) and the length length (4 bits) in bytes
            uint8_t offset_length = (header & 0xF0) >> 4;
            uint8_t length_length = header & 0x0F;

            dataRun run;
            
            std::vector<uint8_t> length_bytes(length_length);
            reader->read(length_bytes.data(), length_length);
            run.cluster_count = read_var_length_number(length_bytes.data(), length_length);

            if (clusters_read + run.cluster_count > total_clusters) {
                run.cluster_count = total_clusters - clusters_read;
            }

            if (offset_length > 0) {
                std::vector<uint8_t> offset_bytes(offset_length);
                reader->read(offset_bytes.data(), offset_length);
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
std::vector<uint8_t> read_data_portion(const std::unique_ptr<Reader>& reader, const dataAttr& attr, uint64_t offset, uint64_t size, uint64_t entry_number) {
    std::vector<uint8_t> result;
    
    uint64_t real_size = size;
    if(offset + real_size > attr.logical_size) {
        real_size = attr.logical_size - offset;
    }
    
    result.resize(real_size);
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * image.entry_size;
    
    if (attr.is_resident) {
        // If the attribute is resident, read the data directly from the MFT entry
        reader->seek(entry_offset + attr.resident_offset + offset, false);
        reader->read(result.data(), real_size);
    } else {
        // If the attribute is non-resident, read the data from the clusters in the run list
        uint64_t bytes_per_cluster = image.bytes_x_sector * image.sectors_x_cluster;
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
                    reader->seek(base_offset + data_offset, false);
                    reader->read(result.data() + bytes_read, bytes_to_read);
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
std::string get_file_name(mftEntry entry) {
    mftAttr* filename_attr = find_attribute(entry, ATTR_FILENAME, 0);
    if (!filename_attr) {
        return "";  
    }

    uint64_t name_offset = 0;
    
    if (filename_attr->header.resident_flag == ATTR_RESIDENT) {
        name_offset = filename_attr->offset + filename_attr->content.resident_attr.offset;
        fileName file_name_struct;
        
        global_reader->seek(image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + 
                          entry.number * image.entry_size + name_offset, false);
        
        if (!StructReader::read(file_name_struct, global_reader.get())) {
            return "";
        }
        
        std::vector<uint16_t> name_buffer(file_name_struct.name_length);
        global_reader->read(reinterpret_cast<uint8_t*>(name_buffer.data()), 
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
void get_attr_def_info() {
    mftEntry entry = read_mft_entry(global_reader, MDF_ATTRDEF);
    mftAttr *attr_def_attr = find_attribute(entry, ATTR_DATA, 0);
    dataAttr attr_def_data = read_data_attribute(global_reader, attr_def_attr, MDF_ATTRDEF);
    std::vector<uint8_t> data_portion = read_data_portion(global_reader, attr_def_data, 0, attr_def_data.logical_size, MDF_ATTRDEF);
    
    std::unordered_map<uint32_t, attrDefEntry> local_attrTypeNames;
    
    size_t num_entries = data_portion.size() / sizeof(attrDef);
    
    for (size_t i = 0; i < num_entries; i++) {
        attrDef def;
        size_t offset = i * sizeof(attrDef);
        
        if (!StructReader::from_bytes(def, std::vector<uint8_t>(
                data_portion.begin() + offset,
                data_portion.begin() + offset + sizeof(attrDef)))) {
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
        
        attrDefEntry info;
        info.name = finalName;
        info.flags = def.flags;
        info.min_size = def.min_size;
        info.max_size = def.max_size;
        
        local_attrTypeNames[def.type] = info;
    }
    
    attrTypeNames = local_attrTypeNames;
}

// Getting $Volume_Information information
void get_volume_info() {
    mftEntry entry = read_mft_entry(global_reader, MDF_VOL);
    mftAttr *volume_info_attr = find_attribute(entry, ATTR_VOLUME_INFO, 0);
    dataAttr volume_info_data = read_data_attribute(global_reader, volume_info_attr, MDF_VOL);
    std::vector<uint8_t> data_portion = read_data_portion(global_reader, volume_info_data, 0, volume_info_data.logical_size, MDF_VOL);    

    volumeInfo local_volume_info = {};
    if (!StructReader::from_bytes(local_volume_info, data_portion)) {
        std::cerr << "Error reading Volume_Information structure" << std::endl;
        return;
    }

    volume_information = local_volume_info;
}

// Getting the name of an attribute based on its type
std::string get_attr_name(uint32_t type) {
    auto it = attrTypeNames.find(type);
    if (it != attrTypeNames.end()) {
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
standardInfo get_stdinf_data(mftAttr* attr, uint64_t entry_number) {
    dataAttr data = read_data_attribute(global_reader, attr, 0);
    auto bytes = read_data_portion(global_reader, data, 0, data.logical_size, entry_number);

    standardInfo result;
    if(!StructReader::from_bytes(result, bytes)) {
        std::cerr << "Error reading vector of bytes" << std::endl; 
        return {};
    }

    return result;
}

// Get attribute custom name
std::string get_attr_custom_name(mftAttr* attr, uint64_t entry_number) {
    int name_offset = attr->header.name_off;
    int name_length = attr->header.name_length;
    if (name_length == 0) return "";
    
    uint64_t offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * image.entry_size + attr->offset + name_offset;
    global_reader->seek(offset, false);
    
    std::string name;
    for (int i = 0; i < name_length*2; i++) {   
        uint8_t c;
        global_reader->read(&c, sizeof(uint8_t));
        if(c == 0) continue;
        name.push_back(c);
    }
    
    return name;
}

/* Processing Indexes */

// Get $INDEX_ROOT header 
idxRoot_head read_index_root_header(mftAttr* attr, uint64_t entry_number) {
    idxRoot_head result;
    
    if (attr->header.type != ATTR_INDEX_ROOT || attr->header.resident_flag != ATTR_RESIDENT) {
        std::cerr << "Invalid attribute for read_index_root" << std::endl;
        return {};
    }
    
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * image.entry_size;
    uint64_t attr_offset = entry_offset + attr->offset + attr->content.resident_attr.offset;
    
    global_reader->seek(attr_offset, false);
    
    if (!StructReader::read(result, global_reader.get())) {
        std::cerr << "Error reading $INDEX_ROOT" << std::endl;
        return {};
    }

    return result;
}

// Process index node header
idxNode_head get_index_node_header() {
    // Strictly after processing the index root header or the index record header
    idxNode_head header;
    if(!StructReader::read(header, global_reader.get())) {
        std::cerr << "Error reading Index Node Header" << std::endl;
        return {};
    }

    return header;
}

// Process index entry header
idxEntry_head get_index_entry_header() {
    // Strictly after process the index node header
    idxEntry_head header;
    if(!StructReader::read(header, global_reader.get())) {
        std::cerr << "Error reading Index Entry Header" << std::endl;
        return {};
    }

    return header;
}

// Get an entry from an index node
idxEntry get_index_entry(bool is_root) {
    // Strictly after processing the index node header, we should have the offset
    idxEntry entry;
    idxEntry_head head = get_index_entry_header();
    uint64_t remaining = head.length_entry - head.length_stream - sizeof(idxEntry_head);
    
    // Process the index entry content depending on its type
    std::vector<uint8_t> content;
    std::vector<uint8_t> vcn;
    content.resize(head.length_stream);
    vcn.resize(sizeof(uint64_t));

    if(head.length_stream > 0) {
        global_reader->read(content.data(), head.length_stream);
    }
    if(head.flags & IDX_SUBNODE) {
        global_reader->read(vcn.data(), sizeof(uint64_t));
        entry.child_vcn = *reinterpret_cast<uint64_t*>(vcn.data());
        remaining -= sizeof(uint64_t);
    }

    entry.head = head;
    entry.content = content;

    // We need to read the remaining
    if(remaining > 0) {
        std::vector<uint8_t> remaining_content;
        remaining_content.resize(remaining);
        global_reader->read(remaining_content.data(), remaining);
    }

    if(!is_root) {
        if(head.flags & IDX_SUBNODE) {        // If it has child, we must read it
            idxNode child = get_index_node(is_root);
            entry.child = &child;
        }
    }

    return entry;
}

// Process an index node an get its entries
idxNode get_index_node(bool is_root) {
    idxNode node;
    idxNode_head header = get_index_node_header();
    uint64_t offset = header.start_off - sizeof(idxNode_head);
    node.head = header;
    global_reader->seek(offset, true);
    // Get entries from the node    
    while(true) {
        idxEntry entry = get_index_entry(is_root);
        node.entries.push_back(entry);
        if(entry.head.flags & IDX_LAST || entry.head.length_stream == 0) break;      // It will still read the last entry (generally empty)
    }
    return node;
}

// Process an index record given its VCN
idxRecord get_index_record(mftAttr *attr, uint64_t entry_number, uint64_t vcn) {
    // $INDEX_ALLOCATION is always non-resident
    idxRecord record;
    idxRecord_head head;
    dataAttr index_alloc_data = read_data_attribute(global_reader, attr, entry_number);

    // Read starting from VCN and just read the head
    std::vector<uint8_t> data_portion = read_data_portion(global_reader, index_alloc_data, vcn * image.bytes_x_sector * image.sectors_x_cluster, sizeof(idxRecord_head), entry_number);

    if(!StructReader::from_bytes(head, data_portion)) {
        std::cerr << "Error reading $INDEX_ALLOCATION record" << std::endl;
        return record;
    }

    record.head = head;

    // Now we can read the node
    idxNode node = get_index_node(false);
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
mftAttr* find_attr_name(mftEntry &entry, uint32_t type, std::string name) {      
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
            if (get_attr_custom_name(&attr, entry.number) == name) {
                return &attr;
            }
        }
    }
    
    return nullptr;
}

// Process a generic index given its entry number and its attribute id (specially for $Quota file)      
idxRoot get_index(uint64_t entry_number, std::string name) {
    idxRoot root;

    mftEntry entry = read_mft_entry(global_reader, entry_number);  
    std::cout << "Read mft entry" << std::endl;

    mftAttr *index_root_attr = find_attr_name(entry, ATTR_INDEX_ROOT, name);
    std::cout << "Find attr" << std::endl;

    std::string file_name = get_file_name(entry);       // We need this to differentiate $Quota $O and $ObjId $O indexes
    idxRoot_head root_head = read_index_root_header(index_root_attr, entry_number);
    std::cout << "Read root head" << std::endl;

    root.head = root_head;

    // First get the index root node,
    idxNode node = get_index_node(true);
    root.node = node;

    // Now we need to examine $INDEX_ALLOCATION nodes/records if it exists
    mftAttr *index_alloc_attr = find_attr_name(entry, ATTR_INDEX_ALLOCATION, name);

    std::vector<std::shared_ptr<idxNode>> owned_nodes;

    if(index_alloc_attr != nullptr) {   
        // We have to check the child nodes of the $INDEX_ROOT node
        for(idxEntry &entry : root.node.entries) {
            if(entry.head.flags & IDX_SUBNODE) {
                // We have a child node, so we need to read it
                idxRecord record = get_index_record(index_alloc_attr, entry_number, entry.child_vcn);
                idxNode node = record.node;
                
                auto node_ptr = std::make_shared<idxNode>(node);
                entry.child = node_ptr.get();
                owned_nodes.push_back(node_ptr);

                std::cout << "Child node:" << std::endl;
                for(idxEntry &child_entry : entry.child->entries) {
                    uint64_t var = 0;
                    for(int i = 0; i < 6; i++) {
                        var |= static_cast<uint64_t>(child_entry.head.file_ref[i]) << (i * 8);
                    }
                    std::cout << var << std::endl;
                }
            }
        }
    }

    return root;
}




