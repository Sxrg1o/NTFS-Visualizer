#include "fs_analyzer/ntfs/entry_proc.h"

#include <algorithm>
#include <cstring>

#include "fs_analyzer/ntfs/attr_proc.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/struct_reader.h"

namespace ntfs {

/*****  Fixups (update sequence array)  *****/

// Every 512-byte block of a protected record ends with the update sequence
// number (USN); the real two bytes are saved in the array at usa_offset.
bool apply_fixup(std::vector<uint8_t>& record, uint16_t usa_offset, uint16_t usa_count) {
    if (usa_count < 2) return false;
    const size_t sectors = static_cast<size_t>(usa_count) - 1;
    if (static_cast<size_t>(usa_offset) + static_cast<size_t>(usa_count) * 2 > record.size()) return false;
    if (sectors * NTFS_FIXUP_BLOCK > record.size()) return false;

    const uint16_t usn = StructReader::u16(record.data() + usa_offset);
    bool ok = true;
    for (size_t i = 1; i <= sectors; i++) {
        uint8_t* sector_end = record.data() + i * NTFS_FIXUP_BLOCK - 2;
        if (StructReader::u16(sector_end) != usn) ok = false;
        std::memcpy(sector_end, record.data() + usa_offset + i * 2, 2);
    }
    return ok;
}

/*****  MFT entries  *****/

uint64_t mft_entry_offset(const NTFSImage& image_meta, uint64_t number) {
    return number * image_meta.entry_size;
}

uint64_t mft_entry_count(FileSystemContext& context) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    if (!image_meta.mft_loaded || image_meta.entry_size == 0) return 0;
    return image_meta.mft_data.logical_size / image_meta.entry_size;
}

static std::vector<uint8_t> read_raw_entry(FileSystemContext& context, uint64_t number) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    std::vector<uint8_t> raw;

    if (!image_meta.mft_loaded) {
        // Bootstrap: the first entries are always at the beginning of the MFT
        raw.resize(image_meta.entry_size);
        const uint64_t offset = image_meta.boot_sector_info.cluster_MFT_start * image_meta.cluster_size
                              + mft_entry_offset(image_meta, number);
        if (!context.reader->read_exact(offset, raw.data(), raw.size())) raw.clear();
        return raw;
    }

    const uint64_t offset = mft_entry_offset(image_meta, number);
    if (offset + image_meta.entry_size > image_meta.mft_data.logical_size) return raw;
    raw = read_data_portion(context, image_meta.mft_data, offset, image_meta.entry_size);
    if (raw.size() != image_meta.entry_size) raw.clear();
    return raw;
}

MFTEntry parse_mft_entry(std::vector<uint8_t> raw, uint64_t number) {
    MFTEntry entry;
    entry.number = number;
    entry.raw = std::move(raw);
    const size_t entry_size = entry.raw.size();

    if (!StructReader::from_bytes(entry.header, entry.raw)) return entry;
    if (entry.header.signature != MFT_MAGIC) return entry;

    entry.fixup_ok = apply_fixup(entry.raw, entry.header.fixup_off, entry.header.fixup_entries);
    StructReader::from_bytes(entry.header, entry.raw); // Header bytes are never touched by fixups, but stay safe

    // Attributes live in [first_attr_off, used_size)
    size_t limit = entry.header.used_size;
    if (limit == 0 || limit > entry_size) limit = entry_size;
    size_t offset = entry.header.first_attr_off;

    while (offset + sizeof(uint32_t) <= limit) {
        const uint32_t type = StructReader::u32(entry.raw.data() + offset);
        if (type == END_OF_ENTRY) break;

        MFTAttr attr;
        if (!StructReader::from_bytes(attr.header, entry.raw, offset)) break;
        // A zero or out-of-bounds length would loop forever or read garbage
        if (attr.header.length < sizeof(MFTAttrHeader) || offset + attr.header.length > limit) break;

        const size_t body = offset + sizeof(MFTAttrHeader);
        const size_t attr_end = offset + attr.header.length;
        if (attr.header.resident_flag == ATTR_RESIDENT) {
            if (body + sizeof(ResidentData) > attr_end) break;
            StructReader::from_bytes(attr.content.resident_attr, entry.raw, body);
        } else {
            if (body + sizeof(NonResidentData) > attr_end) break;
            StructReader::from_bytes(attr.content.non_resident_attr, entry.raw, body);
        }

        if (attr.header.name_length > 0) {
            const size_t name_start = offset + attr.header.name_off;
            const size_t name_bytes = static_cast<size_t>(attr.header.name_length) * 2;
            if (name_start + name_bytes <= attr_end) {
                attr.name = utils::utf16le_to_utf8(entry.raw.data() + name_start, name_bytes);
            }
        }

        attr.offset = static_cast<uint32_t>(offset);
        entry.attrs.push_back(attr);
        offset = attr_end;
    }

    const uint64_t allocated = entry.header.alloc_size ? std::min<uint64_t>(entry.header.alloc_size, entry_size) : entry_size;
    entry.free_space = allocated > limit ? allocated - limit : 0;
    entry.valid = true;
    return entry;
}

// Read an MFT entry by its number
MFTEntry read_mft_entry(FileSystemContext& context, uint64_t number) {
    return parse_mft_entry(read_raw_entry(context, number), number);
}

// Getting allocated entries
std::vector<bool> get_entries_status(FileSystemContext& context, uint64_t start, uint64_t count) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    std::vector<bool> status;

    const uint64_t total_entries = std::min<uint64_t>(mft_entry_count(context), image_meta.mft_bitmap.logical_size * 8);
    if (start >= total_entries || count == 0) return status;
    count = std::min<uint64_t>(count, total_entries - start);

    const uint64_t first_byte = start / 8;
    const uint64_t last_byte = (start + count - 1) / 8;
    std::vector<uint8_t> bitmap = read_data_portion(context, image_meta.mft_bitmap, first_byte, last_byte - first_byte + 1);

    status.reserve(count);
    for (uint64_t i = 0; i < count; i++) {
        const uint64_t bit = start + i;
        const uint64_t byte_index = bit / 8 - first_byte;
        if (byte_index >= bitmap.size()) break;
        status.push_back((bitmap[byte_index] >> (bit % 8)) & 1);
    }
    return status;
}

// Reading MFT entries
std::pair<std::vector<MFTEntry>, size_t> read_entries(FileSystemContext& context, uint64_t start, int count) {
    std::vector<MFTEntry> entries;
    if (count <= 0) return {entries, 0};
    entries.reserve(static_cast<size_t>(count));

    uint64_t current = start;
    const size_t CHUNK_SIZE = 1024;

    while (entries.size() < static_cast<size_t>(count)) {
        auto statuses = get_entries_status(context, current, CHUNK_SIZE);
        if (statuses.empty()) break;

        for (size_t i = 0; i < statuses.size(); ++i) {
            if (!statuses[i]) continue;
            MFTEntry entry = read_mft_entry(context, current + i);
            if (!entry.valid) continue;   // Allocated in the bitmap but unreadable
            entries.push_back(std::move(entry));
            if (entries.size() == static_cast<size_t>(count)) {
                return {entries, current + i + 1 - start};
            }
        }
        current += statuses.size();
    }

    return {entries, current - start};
}

} // namespace ntfs
