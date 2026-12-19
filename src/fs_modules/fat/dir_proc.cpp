#include "fs_analyzer/fat/dir_proc.h"
#include "fs_analyzer/core/context.h"
#include "fs_analyzer/fat/cluster_proc.h"
#include "fs_analyzer/fat/fat_proc.h"
#include "fs_analyzer/fat/fat_structures.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/struct_reader.h"

#include <algorithm>

namespace fat {

namespace {

std::vector<DirItem> parse_entries(const std::vector<uint8_t>& raw_clusters) {
    std::vector<DirItem> entries;
    std::vector<LFNEntry> pending;
    for (size_t i = 0; i + 32 <= raw_clusters.size(); i += 32) {
        if (raw_clusters[i] == 0x00) break;
        if ((raw_clusters[i+11] & 0x3F) == FLAG_LFN) {
            LFNEntry lfn_entry;
            StructReader::from_bytes(lfn_entry, &raw_clusters[i], sizeof(lfn_entry));
            pending.push_back(lfn_entry);
        } else {
            DirItem item;
            StructReader::from_bytes(item.normal_entry, &raw_clusters[i], sizeof(DirEntry));
            for (const LFNEntry& lfn : pending) {
                if (is_deleted(item) || lfn.alloc_status != 0xE5) item.lfn_entries.push_back(lfn);
            }
            pending.clear();
            entries.push_back(item);
        }
    }
    return entries;
}

std::string short_part(const uint8_t* part, size_t size, bool lowercase) {
    while (size > 0 && part[size - 1] == ' ') size--;
    std::string text;
    for (size_t i = 0; i < size; i++) {
        uint8_t c = part[i];
        if (lowercase && c >= 'A' && c <= 'Z') c += 'a' - 'A';
        utils::append_utf8(text, (c < 0x20 || c >= 0x80) ? 0xFFFD : c);
    }
    return text;
}

} // namespace

std::vector<DirItem> read_dir(FileSystemContext& context, uint32_t first_cluster) {
    ClusterChain chain = get_entry_chain(context, first_cluster);
    std::vector<uint8_t> data;
    for (size_t i = 0; i < chain.clusters.size(); i++) {
        std::vector<uint8_t> raw_cluster = read_raw_cluster(context, chain.clusters[i]);
        data.insert(data.end(), raw_cluster.begin(), raw_cluster.end());
    }
    return parse_entries(data);
}

std::vector<DirItem> read_root_dir(FileSystemContext& context){
    const auto& image_meta = std::get<FATImage>(context.metadata);
    FATType type = image_meta.type;
    if (type == FATType::TYPE_32) {
        return read_dir(context, image_meta.boot_sector_info.tail_32.root_dir_cluster);
    } else {
        std::vector<uint8_t> root_data;
        root_data.resize(image_meta.boot_sector_info.head.max_files_root * 32);
        const int64_t got = context.reader->read_at(image_meta.root_dir_offset, root_data.data(), 
            image_meta.boot_sector_info.head.max_files_root * 32);
        root_data.resize(got > 0 ? static_cast<size_t>(got) : 0);
        return parse_entries(root_data);
    }
}

std::string get_short_name(const DirEntry& entry) {
    uint8_t raw[11];
    raw[0] = entry.alloc_status;
    std::copy_n(entry.file_name, 10, raw + 1);
    if (raw[0] == 0xE5) raw[0] = '_';
    else if (raw[0] == 0x05) raw[0] = 0xE5; // Unknown

    if (entry.attributes & FLAG_VOLABEL) return short_part(raw, 11, false);
    std::string name = short_part(raw, 8, entry.reserved & LOWER_BASE);
    const std::string extension = short_part(raw + 8, 3, entry.reserved & LOWER_EXT);
    if (!extension.empty()) name += "." + extension;
    return name;
}

std::string get_item_name(const DirItem& item) {
    const std::vector<LFNEntry>& lfn_entries = item.lfn_entries;
    if (lfn_entries.empty()) {
        return get_short_name(item.normal_entry);
    } else {
        std::vector<uint8_t> raw;
        auto append = [&](const void* part, size_t size) {
            const auto* bytes = static_cast<const uint8_t*>(part);
            raw.insert(raw.end(), bytes, bytes + size);
        };
        for (auto it = lfn_entries.rbegin(); it != lfn_entries.rend(); ++it) {
            append(&it->file_name1, sizeof(it->file_name1));
            append(&it->file_name2, sizeof(it->file_name2));
            append(&it->file_name3, sizeof(it->file_name3));
        }
        return utils::utf16le_to_utf8(raw.data(), raw.size());
    }
}

uint32_t get_first_cluster(const DirItem& item) {
    return static_cast<uint32_t>(item.normal_entry.first_cluster_addr_h) << 16 | item.normal_entry.first_cluster_addr_l;
}

bool is_deleted(const DirItem& item) {
    return item.normal_entry.alloc_status == 0xE5;
}

DosDateTime decode_dos_time(uint16_t day, uint16_t time) {
    DosDateTime date;
    date.year = 1980 + (day >> 9);
    date.month = (day >> 5) & 0x0F;
    date.day = day & 0x1F;
    date.hour = time >> 11;
    date.minute = (time >> 5) & 0x3F;
    date.second = (time & 0x1F) * 2;
    return date;
}

} // namespace fat