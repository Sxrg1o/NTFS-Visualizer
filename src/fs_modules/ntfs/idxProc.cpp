#include "fs_analyzer/ntfs/attrProc.h"
#include "fs_analyzer/utils/StructReader.h"
#include "fs_analyzer/core/read.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/ntfs/entryProc.h"
#include "fs_analyzer/ntfs/idxProc.h"

/* Processing Indexes */

// Get $INDEX_ROOT header
IdxRootHead read_index_root_header(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    IdxRootHead result = {};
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
    IdxNodeHead header = {};
    if(!StructReader::read(header, context.reader.get())) {
        std::cerr << "Error reading Index Node Header" << std::endl;
        return {};
    }

    return header;
}

// Process index entry header
IdxEntryHead get_index_entry_header(FileSystemContext& context) {
    // Strictly after process the index node header
    IdxEntryHead header = {};
    if(!StructReader::read(header, context.reader.get())) {
        std::cerr << "Error reading Index Entry Header" << std::endl;
        return {};
    }

    return header;
}

// Get an entry from an index node
IdxEntry get_index_entry(FileSystemContext& context, bool is_root, std::string attr_name, std::vector<uint8_t>* buffer, uint64_t& offset) {
    IdxEntry entry = {};
    IdxEntryHead head = {};
    uint64_t start_offset = offset;

    if (buffer) {
        StructReader::from_bytes(head, *buffer, offset);
        offset += sizeof(IdxEntryHead);
    } else {
        head = get_index_entry_header(context);
    }

    uint64_t remaining = head.length_entry - sizeof(IdxEntryHead);
    std::vector<uint8_t> content;
    std::vector<uint8_t> vcn(sizeof(uint64_t));

    if(attr_name == "$I30") {
        remaining -= head.length_stream;
        content.resize(head.length_stream);
    } else {
        content.resize(remaining);
        remaining = 0;
    }

    if (buffer) {
        if(head.length_stream > 0) {
            std::memcpy(content.data(), buffer->data() + offset, head.length_stream);
            offset += head.length_stream;
        }

        if(head.flags & IDX_SUBNODE) {
            size_t vcn_offset = start_offset + head.length_entry - sizeof(uint64_t);
            std::memcpy(vcn.data(), buffer->data() + vcn_offset, sizeof(uint64_t));
            entry.child_vcn = *reinterpret_cast<uint64_t*>(vcn.data());
        }
        
        offset = start_offset + head.length_entry;
    } else {
        if(head.length_stream > 0) {
            context.reader->read(content.data(), content.size());
        }
        if(head.flags & IDX_SUBNODE) {
            context.reader->read(vcn.data(), sizeof(uint64_t));
            entry.child_vcn = *reinterpret_cast<uint64_t*>(vcn.data());
            if(remaining > 0) remaining -= sizeof(uint64_t);
        }
        if(remaining > 0) {
            std::vector<uint8_t> temp_rem(remaining);
            context.reader->read(temp_rem.data(), remaining);
        }
    }

    entry.head = head;
    entry.content = content;
    entry.child = nullptr;

    return entry;
}

// Process an index node an get its entries
IdxNode get_index_node(FileSystemContext& context, bool is_root, std::string attr_name, std::vector<uint8_t>* buffer = nullptr, uint64_t offset = 0) {
    IdxNode node = {};
    IdxNodeHead header = {};
    uint64_t current_offset = offset;

    if (buffer) {
        StructReader::from_bytes(header, *buffer, current_offset);
        current_offset = offset + header.start_off; 
    } else {
        header = get_index_node_header(context);
        int64_t delta = header.start_off - sizeof(IdxNodeHead);
        if (delta > 0) context.reader->seek(delta, true);
    }

    node.head = header;

    while(true) {
        IdxEntry entry = get_index_entry(context, is_root, attr_name, buffer, current_offset);
        node.entries.push_back(entry);

        if (buffer && current_offset >= buffer->size()) break; 
        if (entry.head.flags & IDX_LAST) break;
        if (entry.head.length_entry == 0) break; 
    }
    return node;
}

// Process an index record given its VCN
IdxRecord get_index_record(FileSystemContext& context, MFTAttr *attr, uint64_t entry_number, uint64_t vcn, std::string attr_name) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    IdxRecord record = {};
    IdxRecordHead head = {};
    DataAttr index_alloc_data = read_data_attribute(context, attr, entry_number);

    std::vector<uint8_t> data_portion = read_data_portion(context, index_alloc_data,
        vcn * image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster, 
        4096, entry_number);

    if (data_portion.size() < 4 || data_portion[0] != 'I' || data_portion[1] != 'N' || data_portion[2] != 'D' || data_portion[3] != 'X') {
        return record; 
    }

    if(!StructReader::from_bytes(head, data_portion)) {
        return record;
    }
    record.head = head;

    // Maybe incorrect padding
    size_t node_start_offset = 0x18; 
    
    IdxNode node = get_index_node(context, false, attr_name, &data_portion, node_start_offset);
    record.node = node;

    return record;
}

// Process a generic index given its entry number and its attribute id (specially for $Quota file)
IdxRoot get_index(FileSystemContext& context, uint64_t entry_number, std::string name) {
    IdxRoot root = {};
    MFTEntry entry = read_mft_entry(context, entry_number);

    MFTAttr *index_root_attr = find_attr_name(context, entry, ATTR_INDEX_ROOT, name);
    if(index_root_attr == nullptr) return root;

    std::string attr_name = get_attr_custom_name(context, index_root_attr, entry_number);
    IdxRootHead root_head = read_index_root_header(context, index_root_attr, entry_number);

    root.head = root_head;
    root.name = attr_name;
    
    root.node = get_index_node(context, true, attr_name);
    MFTAttr *index_alloc_attr = find_attr_name(context, entry, ATTR_INDEX_ALLOCATION, name);
    
    if (index_alloc_attr == nullptr) {
        index_alloc_attr = find_attribute(entry, ATTR_INDEX_ALLOCATION, 0);
    }

    if(index_alloc_attr != nullptr) {
        for(IdxEntry &node_entry : root.node.entries) {
            if(node_entry.head.flags & IDX_SUBNODE) {
                
                IdxRecord record = get_index_record(context, index_alloc_attr, entry_number, node_entry.child_vcn, attr_name);
                
                if (record.node.entries.size() > 0) {
                    auto node_ptr = std::make_shared<IdxNode>(record.node);
                    node_entry.child = node_ptr;
                }
            }
        }
    }

    return root;
}

std::string get_file_name_from_idxentry(const std::vector<uint8_t>& content) {
    if (content.size() < sizeof(FileNameAttr)) {
        return "[Error: Contenido demasiado corto para cabecera FileName]";
    }

    FileNameAttr file_name_struct;
    if (!StructReader::from_bytes(file_name_struct, content)) {
        return "[Error: No se pudo leer la cabecera del atributo]";
    }

    size_t name_length_bytes = static_cast<size_t>(file_name_struct.name_length) * sizeof(uint16_t);
    size_t required_total_size = sizeof(FileNameAttr) + name_length_bytes;

    if (content.size() < required_total_size) {
        return "[Error: El tamaño del contenido no coincide con el nombre]";
    }

    const uint8_t* name_start_ptr = content.data() + sizeof(FileNameAttr);
    std::vector<uint8_t> name_buffer(name_start_ptr, name_start_ptr + name_length_bytes);

    try {
        return convert_encoding_iconv(name_buffer, "UTF-16LE", "UTF-8");
    } catch (const std::runtime_error& e) {
        return std::string("[Error de conversión: ") + e.what() + "]";
    }
}
