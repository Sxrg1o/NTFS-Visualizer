#include "../../../include/fs_analyzer/ntfs/attrProc.h"
#include "../../../include/fs_analyzer/utils/StructReader.h"
#include "../../../include/fs_analyzer/core/read.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../../../include/fs_analyzer/ntfs/entryProc.h"
#include "../../../include/fs_analyzer/ntfs/idxProc.h"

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
IdxEntry get_index_entry(FileSystemContext& context, bool is_root, std::string attr_name) {
    // Strictly after processing the index node header, we should have the offset
    IdxEntry entry = {};
    IdxEntryHead head = get_index_entry_header(context);
    uint64_t remaining = head.length_entry - sizeof(IdxEntryHead);

    // Process the index entry content depending on its type
    std::vector<uint8_t> content;
    std::vector<uint8_t> vcn;

    if(attr_name == "$I30") {
        remaining -= head.length_stream;
        content.resize(head.length_stream);
    } else {
        content.resize(remaining);
        remaining = 0;
    }

    vcn.resize(sizeof(uint64_t));

    if(head.length_stream > 0) {
        context.reader->read(content.data(), content.size());
    }
    if(head.flags & IDX_SUBNODE) {
        context.reader->read(vcn.data(), sizeof(uint64_t));
        entry.child_vcn = *reinterpret_cast<uint64_t*>(vcn.data());
        if(remaining > 0) remaining -= sizeof(uint64_t);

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
            entry.child = std::make_shared<IdxNode>(get_index_node(context, is_root, attr_name));
        }
    }

    return entry;
}

// Process an index node an get its entries
IdxNode get_index_node(FileSystemContext& context, bool is_root, std::string attr_name) {
    IdxNode node = {};
    IdxNodeHead header = get_index_node_header(context);
    uint64_t offset = header.start_off - sizeof(IdxNodeHead);
    node.head = header;
    context.reader->seek(offset, true);
    // Get entries from the node
    while(true) {
        IdxEntry entry = get_index_entry(context, is_root, attr_name);
        node.entries.push_back(entry);
        if(entry.head.flags & IDX_LAST || entry.head.length_stream == 0) break;      // It will still read the last entry (generally empty)
    }
    return node;
}

// Process an index record given its VCN
IdxRecord get_index_record(FileSystemContext& context, MFTAttr *attr, uint64_t entry_number, uint64_t vcn, std::string attr_name) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    // $INDEX_ALLOCATION is always non-resident
    IdxRecord record = {};
    IdxRecordHead head = {};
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
    IdxNode node = get_index_node(context, false, attr_name);
    record.node = node;

    return record;
}

// Process a generic index given its entry number and its attribute id (specially for $Quota file)
IdxRoot get_index(FileSystemContext& context, uint64_t entry_number, std::string name) {
    IdxRoot root = {};

    MFTEntry entry = read_mft_entry(context, entry_number);

    MFTAttr *index_root_attr = find_attr_name(context, entry, ATTR_INDEX_ROOT, name);

    if(index_root_attr == nullptr) return root;

    std::string attr_name = get_attr_custom_name(context, index_root_attr, entry_number);       // We need this to differentiate $Quota $O and $ObjId $O indexes
    IdxRootHead root_head = read_index_root_header(context, index_root_attr, entry_number);

    root.head = root_head;
    root.name = attr_name;

    // First get the index root node,
    IdxNode node = get_index_node(context, true, attr_name);
    root.node = node;

    // Now we need to examine $INDEX_ALLOCATION nodes/records if it exists
    MFTAttr *index_alloc_attr = find_attr_name(context, entry, ATTR_INDEX_ALLOCATION, name);

    std::vector<std::shared_ptr<IdxNode>> owned_nodes;

    if(index_alloc_attr != nullptr) {
        // We have to check the child nodes of the $INDEX_ROOT node
        for(IdxEntry &entry : root.node.entries) {
            if(entry.head.flags & IDX_SUBNODE) {
                // We have a child node, so we need to read it
                IdxRecord record = get_index_record(context, index_alloc_attr, entry_number, entry.child_vcn, attr_name);
                IdxNode node = record.node;

                auto node_ptr = std::make_shared<IdxNode>(node);
                entry.child = node_ptr;
                owned_nodes.push_back(node_ptr);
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
