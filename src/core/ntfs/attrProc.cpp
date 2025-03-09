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
    uint32_t stream_count = 1;
    // Find the attribute with the specified type and data stream
    for (auto &attr : entry.attrs) {
        if (attr.header.type == type) {
            if (stream_count == data_stream) {
                return &attr;
            }
            stream_count++;
        }
    }
    
    return nullptr;
}

// Getting information about an attribute (resident or non-resident -> runs, offsets, etc.)
dataAttr read_data_attribute(const std::unique_ptr<Reader>& reader, mftAttr* attr, uint64_t entry_number) {
    dataAttr result;
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * 1024;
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
std::vector<uint8_t> read_data_portion(const std::unique_ptr<Reader>& reader, const dataAttr& attr, uint64_t chunk, uint64_t size, uint64_t entry_number) {
    std::vector<uint8_t> result;
    uint64_t offset = chunk * 200;
    
    uint64_t max_chunks = (attr.logical_size + size - 1) / size;
    if (chunk >= max_chunks) {
        chunk = max_chunks - 1;
    }

    uint64_t real_size = size;
    if(offset + real_size > attr.logical_size) {
        real_size = attr.logical_size - offset;
    }
    
    result.resize(real_size);
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * 1024;
    
    if (attr.is_resident) {
        // If the attribute is resident, read the data directly from the MFT entry
        reader->seek(entry_offset + attr.resident_offset + offset, false);
        reader->read(result.data(), real_size);
    } else {
        // If the attribute is non-resident, read the data from the clusters in the run list
        uint64_t bytes_per_cluster = image.bytes_x_sector * image.sectors_x_cluster;
        uint64_t start_cluster = offset / bytes_per_cluster;
        uint64_t end_cluster = (offset + real_size + bytes_per_cluster - 1) / bytes_per_cluster;
        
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
                          entry.number * 1024 + name_offset, false);
        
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

/* Processing Indexes */

// Process $INDEX_ROOT attribute
idxRoot_head read_index_root(mftAttr* attr, uint64_t entry_number) {
    idxRoot_head result;
    
    if (attr->header.type != ATTR_INDEX_ROOT || attr->header.resident_flag != ATTR_RESIDENT) {
        std::cerr << "Invalid attribute for read_index_root" << std::endl;
        return {};
    }
    
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * 1024;
    uint64_t attr_offset = entry_offset + attr->offset + attr->content.resident_attr.offset;
    
    global_reader->seek(attr_offset, false);
    
    if (!StructReader::read(result, global_reader.get())) {
        std::cerr << "Error reading $INDEX_ROOT" << std::endl;
        return {};
    }
    
    return result;
}

// Read a single index entry from the current position
idxEntry read_index_entry(const std::unique_ptr<Reader>& reader) {
    idxEntry entry;
    
    if (!StructReader::read(entry, reader.get())) {
        std::cerr << "Error reading index entry" << std::endl;
        return {};
    }
    
    return entry;
}

// Read index entries from an index node
std::vector<idxEntry> read_index_entries(const std::unique_ptr<Reader>& reader, const idxNode_head& node, uint64_t base_offset) {
    std::vector<idxEntry> entries;
    
    uint64_t current_offset = base_offset + node.start_off;
    uint64_t end_offset = base_offset + node.end_used_off;
    
    reader->seek(current_offset, false);
    
    while (current_offset < end_offset) {
        idxEntry entry = read_index_entry(reader);
        
        // Check if this is the end entry
        if (entry.flags & IDX_LAST) {
            entries.push_back(entry);
            break;
        }
        
        entries.push_back(entry);
        
        current_offset += entry.length_entry;
        reader->seek(current_offset, false);
    }
    
    return entries;
}

// Read entries from $INDEX_ROOT
std::vector<idxEntry> read_index_root_entries(mftAttr* attr, uint64_t entry_number) {
    idxRoot_head root = read_index_root(attr, entry_number);
    
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + entry_number * 1024;
    uint64_t node_offset = entry_offset + attr->offset + attr->content.resident_attr.offset + sizeof(idxRoot_head);
    
    return read_index_entries(global_reader, root.head, node_offset - root.head.start_off);
}

// Read an index record from $INDEX_ALLOCATION
idxRecord_head read_index_record(const std::unique_ptr<Reader>& reader, const dataAttr& idx_alloc, uint64_t vcn) {
    idxRecord_head record;
    
    uint64_t bytes_per_cluster = image.bytes_x_sector * image.sectors_x_cluster;
    uint64_t current_cluster = 0;
    
    for (const auto& run : idx_alloc.runs) {
        if (current_cluster <= vcn && current_cluster + run.cluster_count > vcn) {
            // Found the run containing our VCN (Virtual Cluster Number)
            uint64_t offset = (run.cluster_offset + (vcn - current_cluster)) * bytes_per_cluster;
            reader->seek(offset, false);
            
            if (!StructReader::read(record, reader.get())) {
                std::cerr << "Error reading index record" << std::endl;
                return {};
            }
            
            // Verify signature "INDX"
            if (record.signature != NTFS_IDXREC_MAGIC) {
                std::cerr << "Invalid index record signature" << std::endl;
                return {};
            }
            
            return record;
        }
        
        current_cluster += run.cluster_count;
    }
    
    std::cerr << "VCN not found in index allocation runs" << std::endl;
    return {};
}

// Read entries from an index record
std::vector<idxEntry> read_index_record_entries(const std::unique_ptr<Reader>& reader, const dataAttr& idx_alloc, uint64_t vcn) {
    idxRecord_head record = read_index_record(reader, idx_alloc, vcn);
    
    uint64_t bytes_per_cluster = image.bytes_x_sector * image.sectors_x_cluster;
    uint64_t current_cluster = 0;
    uint64_t record_offset = 0;
    
    for (const auto& run : idx_alloc.runs) {
        if (current_cluster <= vcn && current_cluster + run.cluster_count > vcn) {
            record_offset = (run.cluster_offset + (vcn - current_cluster)) * bytes_per_cluster;
            break;
        }
        
        current_cluster += run.cluster_count;
    }
    
    if (record_offset == 0) {
        std::cerr << "VCN not found in index allocation runs" << std::endl;
        return {};
    }
    
    // Calculate base offset for node entries
    uint64_t node_offset = record_offset + sizeof(idxRecord_head);
    
    return read_index_entries(reader, record.head, node_offset - record.head.start_off);
}

// Get child VCN from an index entry
uint64_t get_child_vcn(const std::unique_ptr<Reader>& reader, const idxEntry& entry, uint64_t entry_offset) {
    if (!(entry.flags & IDX_SUBNODE)) {
        return UINT64_MAX; // No child node
    }
    
    // The VCN is stored after the entry
    uint64_t vcn_offset = entry_offset + entry.length_entry - 8;
    reader->seek(vcn_offset, false);
    
    uint64_t vcn;
    if (!reader->read(reinterpret_cast<uint8_t*>(&vcn), sizeof(vcn))) {
        std::cerr << "Error reading child VCN" << std::endl;
        return UINT64_MAX;
    }
    
    return vcn;
}

// Process directory index to get file list
std::vector<std::string> process_directory_index(mftEntry& entry) {
    std::vector<std::string> file_list;
    
    // Find $INDEX_ROOT attribute with name "$I30" (standard directory index)
    mftAttr* idx_root_attr = nullptr;
    for (auto& attr : entry.attrs) {
        if (attr.header.type == ATTR_INDEX_ROOT) {
            // Añadir lógica para encontrar nombre de atributo
            idx_root_attr = &attr;
            break;
        }
    }
    
    if (!idx_root_attr) {
        std::cerr << "No $INDEX_ROOT attribute found" << std::endl;
        return file_list;
    }
    
    // Read entries from the root node
    auto root_entries = read_index_root_entries(idx_root_attr, entry.number);
    
    // Find $INDEX_ALLOCATION attribute (if it exists)
    mftAttr* idx_alloc_attr = nullptr;
    for (auto& attr : entry.attrs) {
        if (attr.header.type == ATTR_INDEX_ALLOCATION) {
            // Añadir lógica para encontrar nombre de atributo
            idx_alloc_attr = &attr;
            break;
        }
    }
    
    dataAttr idx_alloc_data;
    if (idx_alloc_attr) {
        idx_alloc_data = read_data_attribute(global_reader, idx_alloc_attr, entry.number);
    }
    
    // Process the entries in the index
    std::vector<uint64_t> vcn_queue;
    
    // First process root entries
    uint64_t entry_offset = image.cluster_MFT_start * image.bytes_x_sector * image.sectors_x_cluster + 
                          entry.number * 1024 + idx_root_attr->offset + 
                          idx_root_attr->content.resident_attr.offset + sizeof(idxRoot_head);
    
    for (const auto& idx_entry : root_entries) {
        // Skip the last empty entry
        if (idx_entry.flags & IDX_LAST) {
            // Check if it has a child node
            if (idx_entry.flags & IDX_SUBNODE && idx_alloc_attr) {
                uint64_t child_vcn = get_child_vcn(global_reader, idx_entry, entry_offset);
                if (child_vcn != UINT64_MAX) {
                    vcn_queue.push_back(child_vcn);
                }
            }
            continue;
        }
        
        // For each entry, extract filename from the stream (which is a $FILE_NAME attribute)
        fileName file_name;
        if (idx_entry.length_stream > 0) {
            global_reader->seek(entry_offset + sizeof(idxEntry), false);
            
            if (!StructReader::read(file_name, global_reader.get())) {
                std::cerr << "Error reading $FILE_NAME in index entry" << std::endl;
                continue;
            }
            
            std::vector<uint16_t> name_buffer(file_name.name_length);
            global_reader->read(reinterpret_cast<uint8_t*>(name_buffer.data()), 
                              file_name.name_length * sizeof(uint16_t));
            
            std::string file_name_str;
            for (uint16_t unicode_char : name_buffer) {
                if (unicode_char < 128) { 
                    file_name_str += static_cast<char>(unicode_char);
                } else {
                    file_name_str += '?';
                }
            }
            
            file_list.push_back(file_name_str);
        }
        
        // Check if this entry has child nodes
        if (idx_entry.flags & IDX_SUBNODE && idx_alloc_attr) {
            uint64_t child_vcn = get_child_vcn(global_reader, idx_entry, entry_offset);
            if (child_vcn != UINT64_MAX) {
                vcn_queue.push_back(child_vcn);
            }
        }
        
        // Move to the next entry
        entry_offset += idx_entry.length_entry;
    }
    
    // Process nodes from $INDEX_ALLOCATION if needed
    if (idx_alloc_attr) {
        while (!vcn_queue.empty()) {
            uint64_t current_vcn = vcn_queue.front();
            vcn_queue.erase(vcn_queue.begin());
            
            auto record_entries = read_index_record_entries(global_reader, idx_alloc_data, current_vcn);
            
            // Calculate base offset for the record
            uint64_t bytes_per_cluster = image.bytes_x_sector * image.sectors_x_cluster;
            uint64_t record_offset = 0;
            uint64_t cluster_count = 0;
            
            for (const auto& run : idx_alloc_data.runs) {
                if (cluster_count <= current_vcn && cluster_count + run.cluster_count > current_vcn) {
                    record_offset = (run.cluster_offset + (current_vcn - cluster_count)) * bytes_per_cluster;
                    break;
                }
                cluster_count += run.cluster_count;
            }
            
            entry_offset = record_offset + sizeof(idxRecord_head);
            
            for (const auto& idx_entry : record_entries) {
                // Skip the last empty entry
                if (idx_entry.flags & IDX_LAST) {
                    // Check if it has a child node
                    if (idx_entry.flags & IDX_SUBNODE) {
                        uint64_t child_vcn = get_child_vcn(global_reader, idx_entry, entry_offset);
                        if (child_vcn != UINT64_MAX) {
                            vcn_queue.push_back(child_vcn);
                        }
                    }
                    continue;
                }
                
                // Extract filename
                fileName file_name;
                if (idx_entry.length_stream > 0) {
                    global_reader->seek(entry_offset + sizeof(idxEntry), false);
                    
                    if (!StructReader::read(file_name, global_reader.get())) {
                        std::cerr << "Error reading $FILE_NAME in index entry" << std::endl;
                        continue;
                    }
                    
                    std::vector<uint16_t> name_buffer(file_name.name_length);
                    global_reader->read(reinterpret_cast<uint8_t*>(name_buffer.data()), 
                                      file_name.name_length * sizeof(uint16_t));
                    
                    std::string file_name_str;
                    for (uint16_t unicode_char : name_buffer) {
                        if (unicode_char < 128) { 
                            file_name_str += static_cast<char>(unicode_char);
                        } else {
                            file_name_str += '?';
                        }
                    }
                    
                    file_list.push_back(file_name_str);
                }
                
                // Check if this entry has child nodes
                if (idx_entry.flags & IDX_SUBNODE) {
                    uint64_t child_vcn = get_child_vcn(global_reader, idx_entry, entry_offset);
                    if (child_vcn != UINT64_MAX) {
                        vcn_queue.push_back(child_vcn);
                    }
                }
                
                // Move to the next entry
                entry_offset += idx_entry.length_entry;
            }
        }
    }
    
    return file_list;
}