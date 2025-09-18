#include <vector>
#include <cstdint>

#include "../../../include/fs_analyzer/utils/StructReader.h"
#include "../../../include/fs_analyzer/core/read.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../../../include/fs_analyzer/ntfs/entryProc.h"
#include "../../../include/fs_analyzer/ntfs/attrProc.h"

// Reading an attribute from a reader
MFTAttr read_attribute(FileSystemContext& context) {
    MFTAttr attr;
    MFTAttrHeader header;

    if (!StructReader::read(header, context.reader.get())) {
        std::cerr << "Error reading file/partition" << std::endl;
        return {};
    }
    if(header.resident_flag == ATTR_RESIDENT) {
        // If resident
        if(!StructReader::read(attr.content.resident_attr, context.reader.get())) {
            std::cerr << "Error reading file/partition" << std::endl;
            return {};
        }
    } else {
        // If non-resident
        if(!StructReader::read(attr.content.non_resident_attr, context.reader.get())) {
            std::cerr << "Error reading file/partition" << std::endl;
            return {};
        }
    }
    attr.header = header;
    return attr;
}

// Read an MFT entry by its number
MFTEntry read_mft_entry(FileSystemContext& context, uint64_t number) {
    MFTEntry entry;
    MFTEntryHeader header;
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    // Offset to start of entry
    uint64_t offset = image_meta.boot_sector_info.cluster_MFT_start *
        image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster + number * image_meta.entry_size;
    uint64_t size;
    entry.number = number;
    context.reader->seek(offset, false);
    if (!StructReader::read(header, context.reader.get())) {
        std::cerr << "Error reading file/partition" << std::endl;
        return {};
    }
    entry.header = header;
    context.reader->seek(offset + header.first_attr_off, false);
    offset += header.first_attr_off;
    size = header.first_attr_off;

    while(true) {
        MFTAttr attr = read_attribute(context);
        attr.offset = offset - image_meta.boot_sector_info.cluster_MFT_start *
            image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster - number * image_meta.entry_size;
        // Check if it's the last attribute (END_OF_ENTRY)
        if(attr.header.type == END_OF_ENTRY) break;
        context.reader->seek(offset + attr.header.length, false);
        entry.attrs.push_back(attr);
        offset += attr.header.length;
        size += attr.header.length;
    }
    entry.free_space = image_meta.entry_size - size;

    return entry;
}

// Getting allocated entries
std::vector<bool> get_entries_status(FileSystemContext& context, uint64_t start, uint64_t count) {
    MFTEntry mft_entry = read_mft_entry(context, 0);
    MFTAttr* bitmap_attr = find_attribute(mft_entry, ATTR_BITMAP, 0);
    DataAttr bitmap_data = read_data_attribute(context, bitmap_attr, 0);

    uint64_t start_byte = start / 8;
    uint64_t chunk = start_byte / 200;
    auto bitmap_chunk = read_data_portion(context, bitmap_data, chunk * 200, 200, 0);

    std::vector<bool> status;

    for (uint64_t i = 0; i < count && (i + start) < bitmap_data.logical_size * 8; i++) {
        uint64_t absolute_bit = start + i;
        uint64_t byte_needed = absolute_bit / 8;
        uint64_t chunk_needed = byte_needed / 200;

        if (chunk_needed != chunk) {
            chunk = chunk_needed;
            bitmap_chunk = read_data_portion(context, bitmap_data, chunk * 200, 200, 0);
        }

        uint64_t byte_in_chunk = byte_needed % 200;
        uint64_t bit_in_byte = absolute_bit % 8;

        if (byte_in_chunk < bitmap_chunk.size()) {
            status.push_back((bitmap_chunk[byte_in_chunk] & (1 << bit_in_byte)) != 0);
        }
    }

    return status;
}

// Reading MTF entries
std::pair<std::vector<MFTEntry>, size_t> read_entries(FileSystemContext& context, uint64_t start, int count) {
    std::vector<MFTEntry> entries;
    if (count <= 0) return {entries, 0};
    entries.reserve(count);
    uint64_t current_search_index = start;
    const size_t CHUNK_SIZE = 256;

    while (entries.size() < count) {
        auto statuses = get_entries_status(context, current_search_index, CHUNK_SIZE);
        if (statuses.empty()) break;

        for (size_t i = 0; i < statuses.size(); ++i) {
            if (statuses[i]) {
                entries.push_back(read_mft_entry(context, current_search_index + i));
                if (entries.size() == count) return {entries, current_search_index + i + 1 - start};
            }
        }
        current_search_index += statuses.size();
    }

    return {entries, current_search_index - start};
}
