#include "fs_analyzer/fat/fat_proc.h"
#include "fs_analyzer/fat/fat_structures.h"
#include "fs_analyzer/utils/struct_reader.h"

#include <algorithm>

namespace fat {

namespace {

// Byte of the FAT where the entry of cluster n starts (FAT12 entries are 1.5 bytes)
uint64_t entry_byte(uint64_t n, FATType type) {
    return n * type / 8;
}

// Bytes that must be readable from entry_byte(n) to decode the entry
uint64_t entry_read_size(FATType type) {
    return type == TYPE_32 ? 4 : 2;
}

// Raw value of the entry of cluster n; p points to entry_byte(n)
uint32_t raw_entry(const uint8_t* p, uint64_t n, FATType type) {
    switch (type) {
    case TYPE_12: {
        const uint16_t v = StructReader::u16(p);
        return (n % 2 == 0) ? (v & 0x0FFF) : (v >> 4);
    }
    case TYPE_16: return StructReader::u16(p);
    case TYPE_32: return StructReader::u32(p) & 0x0FFFFFFF;
    }
    return 0;
}

FatEntry classify_entry(uint32_t raw, FATType type, uint64_t total_clusters) {
    uint32_t bad = fat32_bad;
    uint32_t eoc = fat32_eof;
    if (type == TYPE_12) { bad = fat12_bad; eoc = fat12_eof; }
    if (type == TYPE_16) { bad = fat16_bad; eoc = fat16_eof; }

    FatEntry entry;
    entry.raw = raw;
    if (raw == 0) entry.type = Free;
    else if (raw == bad) entry.type = Bad;
    else if (raw >= eoc) entry.type = EOC;
    else if (raw < 2 || raw > total_clusters + 1) entry.type = Reserved;
    else entry.type = Next;
    return entry;
}

uint64_t fat_start_offset(const FATImage& image_meta, uint32_t fat_index) {
    const BootSectorCommon& bsc = image_meta.boot_sector_info.head;
    return static_cast<uint64_t>(bsc.reserved_size) * bsc.bytes_per_sector +
           static_cast<uint64_t>(fat_index) * image_meta.fat_size_bytes;
}

std::vector<FatEntry> read_fat_entries_at(FileSystemContext& context, uint64_t fat_offset, uint64_t first, uint64_t count) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    const FATType type = image_meta.type;
    const uint64_t end_total = image_meta.total_clusters + 2;

    std::vector<FatEntry> entries;
    if (first < 2 || first >= end_total || count == 0) return entries;
    const uint64_t end = first + std::min(count, end_total - first);

    // Rounded up for FAT12
    const uint64_t start_byte = entry_byte(first, type);
    const uint64_t end_byte = (end * type + 7) / 8;
    std::vector<uint8_t> fat(end_byte - start_byte);
    const int64_t got = context.reader->read_at(fat_offset + start_byte, fat.data(), fat.size());
    const uint64_t available = got > 0 ? static_cast<uint64_t>(got) : 0;

    entries.reserve(end - first);
    for (uint64_t cluster = first; cluster < end; cluster++) {
        const uint64_t offset = entry_byte(cluster, type) - start_byte;
        if (offset + entry_read_size(type) > available) break;
        entries.push_back(classify_entry(raw_entry(fat.data() + offset, cluster, type), type, image_meta.total_clusters));
    }
    return entries;
}

} // namespace

std::vector<FatEntry> read_fat_entries(FileSystemContext& context, uint64_t first, uint64_t count) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    return read_fat_entries_at(context, image_meta.fat_offset, first, count);
}

std::vector<FatEntry> read_fat_entries(FileSystemContext& context, uint64_t first, uint64_t count, uint32_t fat_index) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    if (fat_index >= image_meta.boot_sector_info.head.n_fats) return {};
    return read_fat_entries_at(context, fat_start_offset(image_meta, fat_index), first, count);
}

FatEntry read_fat_entry(FileSystemContext& context, uint64_t cluster) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    FatEntry entry;
    entry.raw = static_cast<uint32_t>(cluster);
    entry.type = Reserved;
    if (cluster < 2 || cluster > image_meta.total_clusters + 1) return entry;

    const std::vector<FatEntry> entries = read_fat_entries(context, cluster, 1);
    if (!entries.empty()) return entries.front();
    entry.type = ReadError;
    return entry;
}

FATComparison compare_fat(FileSystemContext& context, uint32_t fat_index) {
    constexpr uint64_t CLUSTERS_PER_BLOCK = 1ULL << 18;
    constexpr size_t MAX_DIFFS = 10000;
    FATComparison result;

    const auto& image_meta = std::get<FATImage>(context.metadata);
    if (fat_index >= image_meta.boot_sector_info.head.n_fats) return result;

    const uint64_t other_offset = fat_start_offset(image_meta, fat_index);
    if (other_offset == image_meta.fat_offset) return result;

    const uint64_t end_total = image_meta.total_clusters + 2;

    for (uint64_t start = 2; start < end_total; start += CLUSTERS_PER_BLOCK) {
        const uint64_t expected = std::min(CLUSTERS_PER_BLOCK, end_total - start);
        const std::vector<FatEntry> active = read_fat_entries_at(context, image_meta.fat_offset, start, expected);
        const std::vector<FatEntry> other = read_fat_entries_at(context, other_offset, start, expected);

        const size_t common = std::min(active.size(), other.size());
        for (size_t i = 0; i < common; i++) {
            if (active[i].raw != other[i].raw) {
                result.total++;
                if (result.diffs.size() < MAX_DIFFS) {
                    result.diffs.push_back(FATDiff{
                        static_cast<uint32_t>(start + i),
                        active[i],
                        other[i]
                    });
                }
            }
        }
        if (common < expected) {
            result.complete = false;
            break;
        }
    }

    return result;
}

ClusterChain get_entry_chain(FileSystemContext& context, uint64_t first_cluster) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    const uint64_t end_total = image_meta.total_clusters + 2;

    ClusterChain chain;
    chain.last.raw = static_cast<uint32_t>(first_cluster);
    chain.last.type = Reserved;
    if (first_cluster < 2 || first_cluster >= end_total) return chain;

    // Entries are read in aligned windows of one sector of FAT (512 bytes)
    constexpr uint64_t WINDOW_BYTES = 512;
    const uint64_t window_size = WINDOW_BYTES * 8 / image_meta.type;
    std::vector<FatEntry> window;
    uint64_t window_first = 0;
    auto entry_of = [&](uint64_t cluster, FatEntry& entry) {
        if (cluster < window_first || cluster >= window_first + window.size()) {
            window_first = std::max<uint64_t>(2, cluster - cluster % window_size);
            window = read_fat_entries(context, window_first, window_size);
            if (cluster >= window_first + window.size()) return false;
        }
        entry = window[cluster - window_first];
        return true;
    };

    // A cluster seen twice closes a cycle
    constexpr size_t SHORT_CHAIN = 64;
    std::vector<bool> visited;
    auto seen = [&](uint32_t next) {
        if (!visited.empty()) return static_cast<bool>(visited[next]);
        return std::find(chain.clusters.begin(), chain.clusters.end(), next) != chain.clusters.end();
    };

    uint64_t cluster = first_cluster;
    while (true) {
        chain.clusters.push_back(static_cast<uint32_t>(cluster));
        if (!visited.empty()) {
            visited[cluster] = true;
        } else if (chain.clusters.size() > SHORT_CHAIN) {
            visited.assign(end_total, false);
            for (uint32_t c : chain.clusters) visited[c] = true;
        }

        if (!entry_of(cluster, chain.last)) {
            chain.last.raw = 0;
            chain.last.type = ReadError;
            break;
        }
        if (chain.last.type != Next || seen(chain.last.raw)) break;
        cluster = chain.last.raw;
    }
    return chain;
}

} // namespace fat
