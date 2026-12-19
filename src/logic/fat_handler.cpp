#include "logic/fat_handler.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <iostream>
#include <sstream>

#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/fat/fat_proc.h"
#include "fs_analyzer/fat/fat_structures.h"
#include "fs_analyzer/utils/error.h"
#include "fs_analyzer/fat/cluster_proc.h"
#include "fs_analyzer/fat/boot_proc.h"
#include "fs_analyzer/fat/dir_proc.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/struct_reader.h"
#include "logic/fat_models.h"
#include "logic/format.h"

using namespace fat;
using namespace logic::text;

namespace logic {
namespace {

// Text field padded with spaces ("NO NAME    " -> "NO NAME")
std::string padded_str(const uint8_t* data, size_t size) {
    std::string text(reinterpret_cast<const char*>(data), size);
    const size_t end = text.find_last_not_of(' ');
    return end == std::string::npos ? std::string() : text.substr(0, end + 1);
}

// "1234-ABCD", as DOS and Windows show the volume serial number
std::string serial_str(uint32_t serial) {
    char text[16];
    std::snprintf(text, sizeof(text), "%04X-%04X", serial >> 16, serial & 0xFFFF);
    return text;
}

std::vector<ClusterRun> cluster_runs(const std::vector<uint32_t>& clusters) {
    std::vector<ClusterRun> runs;
    for (uint32_t cluster : clusters) {
        if (!runs.empty() && cluster == runs.back().last + 1) runs.back().last = cluster;
        else runs.push_back({cluster, cluster});
    }
    return runs;
}

std::string run_str(const ClusterRun& run) {
    if (run.first == run.last) return std::to_string(run.first);
    return std::to_string(run.first) + "–" + std::to_string(run.last);
}

// "14–16 → 20–22 → 26–28"; past MAX_RUNS only the first and last runs are shown
std::string chain_summary(const std::vector<ClusterRun>& runs) {
    constexpr size_t MAX_RUNS = 8, HEAD = 5, TAIL = 2;
    std::string out;
    for (size_t i = 0; i < runs.size(); i++) {
        if (runs.size() > MAX_RUNS && i == HEAD) {
            out += " → … (" + std::to_string(runs.size() - HEAD - TAIL) + " more runs)";
            i = runs.size() - TAIL - 1;
            continue;
        }
        if (!out.empty()) out += " → ";
        out += run_str(runs[i]);
    }
    return out;
}

// Why the walk stopped: `last` is the entry of `last_cluster`, the last one of the chain
std::string chain_end(const FatEntry& last, uint32_t last_cluster) {
    const std::string at = std::to_string(last_cluster);
    switch (last.type) {
    case EOC: return "End of chain";
    // The walk only stops on a Next entry when it points to a cluster already seen
    case Next: return "Cycle: " + at + " points back to " + std::to_string(last.raw);
    case Free: return "Broken: the entry of " + at + " is free (0)";
    case Bad: return "Broken: " + at + " is marked as bad";
    case Reserved: return "Broken: " + at + " points to " + std::to_string(last.raw) + ", not a data cluster";
    case ReadError: return "The FAT could not be read after " + at;
    }
    return "";
}

FATChainInfo chain_info(const ClusterChain& chain) {
    FATChainInfo info;
    info.n_clusters = chain.clusters.size();
    info.last = chain.last;
    info.runs = cluster_runs(chain.clusters);
    if (!chain.clusters.empty()) {
        info.summary = chain_summary(info.runs);
        info.end = chain_end(chain.last, chain.clusters.back());
        info.broken = chain.last.type != EOC;
    }
    return info;
}

std::string fat_type_name(FATType type) {
    switch (type) {
    case TYPE_12: return "FAT12";
    case TYPE_16: return "FAT16";
    case TYPE_32: return "FAT32";
    }
    return "FAT";
}

/***** FAT Copies *****/

FATCopiesInfo compare_copies(FileSystemContext& context) {
    const auto& meta = std::get<FATImage>(context.metadata);
    FATCopiesInfo info;
    info.n_fats = meta.boot_sector_info.head.n_fats;
    if (info.n_fats < 2) {
        info.summary = "1 FAT · no copy to compare with";
        return info;
    }
    // Only FAT32 can turn mirroring off
    const uint16_t flags = meta.type == TYPE_32 ? meta.boot_sector_info.tail_32.write_to_fat : 0;
    info.mirrored = !(flags & 0x80);
    info.active = info.mirrored ? 0 : flags & 0x0F;
    info.other = info.active == 0 ? 1 : 0;

    const FATComparison comparison = compare_fat(context, info.other);
    info.n_diffs = comparison.total;
    info.diff_clusters.reserve(comparison.diffs.size());
    for (const FATDiff& diff : comparison.diffs) info.diff_clusters.push_back(diff.cluster);
    info.warning = !comparison.complete || (info.mirrored && comparison.total > 0);

    const std::string other = "FAT " + std::to_string(info.other);
    info.summary = std::to_string(info.n_fats) + " FATs · " +
                   (info.mirrored ? "mirrored" : "only FAT " + std::to_string(info.active) + " is active") + " · ";
    if (comparison.total > 0) {
        info.summary += group_digits(comparison.total) + (comparison.total == 1 ? " entry differs" : " entries differ") + " in " + other;
    } else if (comparison.complete) {
        info.summary += info.n_fats == 2 ? "identical" : "FAT " + std::to_string(info.active) + " and " + other + " are identical";
    }
    if (!comparison.complete) {
        info.summary += std::string(comparison.total > 0 ? ", and " : "") + "the FATs could not be read to the end";
    }
    return info;
}

std::optional<FatEntry> differing(const FatEntry& active, const FatEntry& other) {
    if (active.raw == other.raw) return std::nullopt;
    return other;
}

/***** Directory entries *****/

std::vector<DirItem> read_directory(FileSystemContext& context, uint32_t first_cluster) {
    return first_cluster == 0 ? read_root_dir(context) : read_dir(context, first_cluster);
}

std::string dos_datetime_str(uint16_t day, uint16_t time, uint8_t hundredths = 0) {
    const DosDateTime date = decode_dos_time(day, time);
    if (date.month == 0 || date.day == 0) return "Not set";
    char text[64];
    std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d", date.year, date.month, date.day,
                  date.hour, date.minute, date.second + hundredths / 100);
    return text;
}

std::string attributes_str(uint8_t attributes) {
    static const FlagNames names = {
        {FLAG_RDONLY, "Read-only"}, {FLAG_HIDDEN, "Hidden"}, {FLAG_SYSTEM, "System"},
        {FLAG_VOLABEL, "Volume label"}, {FLAG_DIR, "Directory"}, {FLAG_ARCH, "Archive"},
    };
    return flags_str(attributes, 2, names);
}

DirEntrySummary dir_entry_summary(const DirItem& item, uint32_t index) {
    const DirEntry& entry = item.normal_entry;
    DirEntrySummary summary;
    summary.index = index;
    summary.name = get_item_name(item);
    summary.is_volume_label = entry.attributes & FLAG_VOLABEL;
    summary.is_directory = !summary.is_volume_label && (entry.attributes & FLAG_DIR);
    summary.is_deleted = is_deleted(item);
    summary.first_cluster = get_first_cluster(item);
    summary.size = entry.file_size;
    summary.modified = dos_datetime_str(entry.write_day, entry.write_time);
    return summary;
}

template<typename T>
void append_bytes(std::vector<uint8_t>& out, const T& entry) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&entry);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

std::string lfn_text(const uint8_t* data, size_t size) {
    const uint16_t first = StructReader::u16(data);
    if (first == 0x0000 || first == 0xFFFF) return "(padding)";
    return utils::utf16le_to_utf8(data, size);
}

std::string lfn_sequence_str(uint8_t sequence) {
    if (sequence == 0xE5) return "0xE5 (deleted, number lost)";
    return hex(sequence, 2) + " (part " + std::to_string(sequence & 0x1F) + ((sequence & 0x40) ? ", last)" : ")");
}

DirSlot lfn_slot(const LFNEntry& lfn, size_t number) {
    DirSlot slot;
    append_bytes(slot.raw_bytes, lfn);
    const uint8_t* raw = slot.raw_bytes.data();
    std::vector<uint8_t> text(raw + 1, raw + 11);
    text.insert(text.end(), raw + 14, raw + 26);
    text.insert(text.end(), raw + 28, raw + 32);

    slot.name = "LFN " + std::to_string(number);
    slot.text = lfn_text(text.data(), text.size());
    slot.fields = {
        {"Sequence", lfn_sequence_str(lfn.alloc_status), 0, 1},
        {"Characters 1-5", lfn_text(raw + 1, 10), 1, 10},
        {"Attributes", hex(lfn.attributes, 2) + " (Long name)", 11, 1},
        {"Checksum", hex(lfn.checksum, 2), 13, 1},
        {"Characters 6-11", lfn_text(raw + 14, 12), 14, 12},
        {"Characters 12-13", lfn_text(raw + 28, 4), 28, 4},
    };
    return slot;
}

DirSlot short_slot(const DirItem& item) {
    static const FlagNames lowercase = {{LOWER_BASE, "Name"}, {LOWER_EXT, "Extension"}};
    const DirEntry& entry = item.normal_entry;
    DirSlot slot;
    append_bytes(slot.raw_bytes, entry);
    slot.name = "8.3";
    slot.text = get_short_name(entry);
    slot.fields = {
        {"Short Name", slot.text, 0, 11},
        {"Attributes", attributes_str(entry.attributes), 11, 1},
        {"Lowercase Flags", flags_str(entry.reserved, 2, lowercase), 12, 1},
        {"Created", dos_datetime_str(entry.created_day, entry.created_time_h, entry.created_time_t), 13, 5},
        {"Accessed", dos_datetime_str(entry.access_day, 0).substr(0, 10), 18, 2},
        {"First Cluster (high)", std::to_string(entry.first_cluster_addr_h), 20, 2},
        {"Modified", dos_datetime_str(entry.write_day, entry.write_time), 22, 4},
        {"First Cluster (low)", std::to_string(entry.first_cluster_addr_l) +
                                " (cluster " + std::to_string(get_first_cluster(item)) + ")", 26, 2},
        {"File Size", bytes_str(entry.file_size), 28, 4},
    };
    return slot;
}

DirSlot join_slots(const std::vector<DirSlot>& slots) {
    DirSlot all;
    for (const DirSlot& slot : slots) {
        const auto base = static_cast<uint32_t>(all.raw_bytes.size());
        for (BootSectorField field : slot.fields) {
            field.description = slot.name + ": " + field.description;
            field.offset += base;
            all.fields.push_back(field);
        }
        all.raw_bytes.insert(all.raw_bytes.end(), slot.raw_bytes.begin(), slot.raw_bytes.end());
    }
    return all;
}

FATChainInfo dir_entry_chain(FileSystemContext& context, const DirEntrySummary& entry) {
    FATChainInfo info;
    if (entry.first_cluster == 0) {
        info.end = entry.is_directory ? "Root directory" : "No clusters";
        return info;
    }
    if (entry.is_deleted) {
        info.end = "Deleted: its chain is no longer in the FAT";
        return info;
    }
    info = chain_info(get_entry_chain(context, entry.first_cluster));
    if (info.runs.empty()) {
        info.end = "Broken: " + std::to_string(entry.first_cluster) + " is not a data cluster";
        info.broken = true;
    }
    return info;
}

} // namespace

/***** Opening *****/

std::unique_ptr<FATHandler> FATHandler::open(const std::string& path, bool is_partition, std::string* error) {

    std::string open_error;
    auto context = create_context(path, is_partition, &open_error);
    if (!context) {
        utils::set_error(error, open_error);
        return nullptr;
    }
    if (identify_filesystem(*context) != FSType::FS_FAT) {
        utils::set_error(error, "'" + path + "' is not an FAT file system: it has an incorrect geometry");
        return nullptr;
    }
    return create(std::move(context), path, is_partition, error);
}

std::unique_ptr<FATHandler> FATHandler::create(std::unique_ptr<FileSystemContext> context,
                                                 const std::string& path, bool is_partition,
                                                 std::string* error) {
    if (!context || context->type != FSType::FS_FAT) {
        utils::set_error(error, "'" + path + "' is not an FAT file system.");
        return nullptr;
    }
    std::string init_error;
    if (!initialize(*context, &init_error)) {
        utils::set_error(error, "FAT metadata could not be initialized: " + init_error);
        return nullptr;
    }

    std::unique_ptr<FATHandler> handler(new FATHandler(path, is_partition));
    handler->context_ = std::move(context);

    const auto& meta = std::get<FATImage>(handler->context_->metadata);
    const ClusterTotals totals = count_clusters(*handler->context_);
    DataAreaInfo& info = handler->data_area_;
    info.total_clusters = meta.total_clusters;
    info.cluster_size_bytes = meta.cluster_size;
    info.total_size_bytes = meta.total_clusters * meta.cluster_size;
    info.clusters_per_page = CLUSTERS_X_CHUNK;
    info.total_pages = cluster_chunk_count(*handler->context_);
    info.used_clusters = totals.used;
    info.free_clusters = totals.free;
    info.bad_clusters = totals.bad;
    handler->copies_ = compare_copies(*handler->context_);
    return handler;
}

/***** Boot Sector *****/

BootSectorInfo FATHandler::boot_sector_info() {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& meta = std::get<FATImage>(context_->metadata);
    const BootSector& bs = meta.boot_sector_info;
    BootSectorInfo info;

    const auto* raw = reinterpret_cast<const uint8_t*>(&bs);
    info.raw_bytes.assign(raw, raw + sizeof(BootSector));

    const BootSectorCommon& bsc = bs.head;
    const bool is_fat32 = meta.type == TYPE_32;
    const auto at_byte = [](uint64_t offset) { return "at byte " + group_digits(offset); };
    // Only one of the two total sector fields is used; the volume geometry goes next to it
    const std::string geometry = " (data area " + at_byte(meta.data_offset) + ", " + group_digits(meta.total_clusters) + " clusters)";
    const bool small_total = bsc.total_sectors_small != 0;

    // Fields shared by FAT12/16/32 (offsets 0-35)
    info.fields = {
        {"Jump Instruction", hex_bytes(bsc.jump_instruction, 3), 0, 3},
        {"OEM Name", padded_str(raw + 3, 8), 3, 8},
        {"Bytes Per Sector", std::to_string(bsc.bytes_per_sector), 11, 2},
        {"Sectors Per Cluster", std::to_string(bsc.sectors_per_cluster) + " (cluster = " + bytes_str(meta.cluster_size) + ")", 13, 1},
        {"Reserved Sectors", std::to_string(bsc.reserved_size) + " (FAT 0 " + at_byte(uint64_t{bsc.reserved_size} * bsc.bytes_per_sector) + ")", 14, 2},
        {"Number of FATs", std::to_string(bsc.n_fats), 16, 1},
        {"Root Directory Entries", is_fat32 ? "0 (FAT32: the root directory is a cluster chain)"
                                            : std::to_string(bsc.max_files_root) + " (" + at_byte(meta.root_dir_offset) + ")", 17, 2},
        {"Total Sectors (16-bit)", std::to_string(bsc.total_sectors_small) + (small_total ? geometry : " (uses the 32-bit field)"), 19, 2},
        {"Media Descriptor", hex(bsc.media_type, 2), 21, 1},
        {"Sectors Per FAT (16-bit)", std::to_string(bsc.fat_size) + (bsc.fat_size == 0 ? " (FAT32: uses the 32-bit field)" : " (FAT = " + bytes_str(meta.fat_size_bytes) + ")"), 22, 2},
        {"Sectors Per Track", std::to_string(bsc.sectors_per_track), 24, 2},
        {"Number of Heads", std::to_string(bsc.total_heads), 26, 2},
        {"Hidden Sectors", std::to_string(bsc.sectors_partition) + " (sectors before the partition)", 28, 4},
        {"Total Sectors (32-bit)", std::to_string(bsc.total_sectors_big) + (small_total ? "" : geometry), 32, 4},
    };

    // The extended fields depend on the type; serial, label and type exist only with signature 0x29
    const auto add_extended = [&](uint8_t drive, uint8_t ext_signature, uint32_t serial, const uint8_t* label,
                                  uint64_t type_label, uint32_t base) {
        const auto* type_text = reinterpret_cast<const uint8_t*>(&type_label);
        const std::string valid = ext_signature == 0x29 ? " (serial, label and type present)" : " (serial, label and type not present)";
        info.fields.push_back({"Drive Number", hex(drive, 2), base, 1});
        info.fields.push_back({"Extended Boot Signature", hex(ext_signature, 2) + valid, base + 2, 1});
        info.fields.push_back({"Volume Serial Number", serial_str(serial), base + 3, 4});
        info.fields.push_back({"Volume Label", padded_str(label, 11), base + 7, 11});
        // The type label is informative only: the real type comes from the number of clusters
        info.fields.push_back({"File System Type Label", padded_str(type_text, 8) +
                                                         " (detected: " + fat_type_name(meta.type) + ")", base + 18, 8});
    };

    if (is_fat32) {
        const BootSector32& t = bs.tail_32;
        const uint16_t flags = t.write_to_fat;
        const std::string mirroring = (flags & 0x80) ? "only FAT " + std::to_string(flags & 0x0F) + " is active"
                                                     : "mirrored to all FATs";
        info.fields.push_back({"Sectors Per FAT (32-bit)", std::to_string(t.fat_size) + " (FAT = " + bytes_str(meta.fat_size_bytes) + ")", 36, 4});
        info.fields.push_back({"Extended Flags", hex(flags, 4) + " (" + mirroring + ", " + at_byte(meta.fat_offset) + ")", 40, 2});
        info.fields.push_back({"File System Version", std::to_string(t.majmin_version >> 8) + "." + std::to_string(t.majmin_version & 0xFF), 42, 2});
        info.fields.push_back({"Root Directory Cluster", std::to_string(t.root_dir_cluster) + " (" + at_byte(meta.root_dir_offset) + ")", 44, 4});
        info.fields.push_back({"FSInfo Sector", std::to_string(t.fsinfo_sector), 48, 2});
        info.fields.push_back({"Backup Boot Sector", std::to_string(t.bootbackup_sector), 50, 2});
        add_extended(t.drive_number, t.extboot_signature, t.serial_number, t.volume_label, t.type_label, 64);
    } else {
        const BootSector1216& t = bs.tail_1216;
        add_extended(t.drive_number, t.extboot_signature, t.serial_number, t.volume_label, t.type_label, 36);
    }
    info.fields.push_back({"Boot Signature", hex(bs.tail_32.signature, 4), 510, 2});
    return info;
}

/***** Data area *****/

DataAreaInfo FATHandler::data_area_info() {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_area_;
}

ClusterChunk FATHandler::cluster_chunk(uint64_t page) {
    std::lock_guard<std::mutex> lock(mutex_);
    return make_cluster_chunk(analyze_clusters(*context_, page));
}

std::vector<uint8_t> FATHandler::raw_cluster_bytes(uint64_t cluster_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    return read_raw_cluster(*context_, cluster_number);
}

uint64_t FATHandler::cluster_byte_offset(uint64_t cluster_number) const {
    // FAT numbers data clusters from 2, at the start of the data area
    return cluster_offset(std::get<FATImage>(context_->metadata), cluster_number);
}

uint32_t FATHandler::entry_bits() const {
    return std::get<FATImage>(context_->metadata).type;
}

/***** FAT *****/

std::vector<FATEntrySummary> FATHandler::list_fat_entries(uint32_t first_cluster, uint32_t count) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<fat::FatEntry> entries = read_fat_entries(*context_, first_cluster, count);
    std::vector<FATEntrySummary> result;
    for (uint32_t i = 0; i < entries.size(); i++) {
        result.push_back({first_cluster+i, entries[i].raw, entries[i].type, std::nullopt});
    }
    if (copies_.n_diffs == 0) return result;

    const std::vector<fat::FatEntry> others = read_fat_entries(*context_, first_cluster, count, copies_.other);
    for (size_t i = 0; i < std::min(entries.size(), others.size()); i++) {
        result[i].other = differing(entries[i], others[i]);
    }
    return result;
}

FATEntryLayout FATHandler::get_fat_entry_layout(uint64_t cluster) {
    std::lock_guard<std::mutex> lock(mutex_);
    FATEntryLayout layout;
    layout.cluster = static_cast<uint32_t>(cluster);
    layout.entry = read_fat_entry(*context_, cluster);
    layout.chain.last = layout.entry;
    if (copies_.n_diffs > 0) {
        const std::vector<FatEntry> other = read_fat_entries(*context_, cluster, 1, copies_.other);
        if (!other.empty()) layout.other = differing(layout.entry, other.front());
    }
    if (layout.entry.type == Free || layout.entry.type == Bad) return layout;

    layout.chain = chain_info(get_entry_chain(*context_, cluster));
    return layout;
}

/***** Directories *****/

std::vector<DirEntrySummary> FATHandler::list_directory(uint32_t first_cluster) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::vector<DirItem> items = read_directory(*context_, first_cluster);
    std::vector<DirEntrySummary> result;
    result.reserve(items.size());
    for (uint32_t i = 0; i < items.size(); i++) result.push_back(dir_entry_summary(items[i], i));
    return result;
}

DirEntryLayout FATHandler::get_dir_entry_layout(uint32_t dir_cluster, uint32_t index) {
    std::lock_guard<std::mutex> lock(mutex_);
    DirEntryLayout layout;
    const std::vector<DirItem> items = read_directory(*context_, dir_cluster);
    if (index >= items.size()) return layout;

    const DirItem& item = items[index];
    layout.summary = dir_entry_summary(item, index);
    layout.short_name = get_short_name(item.normal_entry);
    const size_t n_lfn = item.lfn_entries.size();
    for (size_t i = 0; i < n_lfn; i++) layout.disk_slots.push_back(lfn_slot(item.lfn_entries[i], n_lfn - i));
    layout.disk_slots.push_back(short_slot(item));
    layout.all = join_slots(layout.disk_slots);
    layout.chain = dir_entry_chain(*context_, layout.summary);
    return layout;
}

} // namespace logic
