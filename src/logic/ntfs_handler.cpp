#include "logic/ntfs_handler.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <iostream>
#include <sstream>

#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/ntfs/attrProc.h"
#include "fs_analyzer/ntfs/bootProc.h"
#include "fs_analyzer/ntfs/clusterProc.h"
#include "fs_analyzer/ntfs/entryProc.h"
#include "fs_analyzer/ntfs/idxProc.h"
#include "fs_analyzer/utils/StructReader.h"

namespace logic {

int IndexTreeDisplayNode::row() const {
    if (!parent) return 0;
    for (size_t i = 0; i < parent->children.size(); i++) {
        if (parent->children[i].get() == this) return static_cast<int>(i);
    }
    return 0;
}

namespace {

/***** Formatting helpers *****/

std::string hex(uint64_t value, int width = 0) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%0*llX", width, static_cast<unsigned long long>(value));
    return buf;
}

std::string hex_bytes(const uint8_t* data, size_t size, size_t max_bytes = 32) {
    std::string out;
    char buf[4];
    for (size_t i = 0; i < size && i < max_bytes; i++) {
        std::snprintf(buf, sizeof(buf), "%02X", data[i]);
        if (!out.empty()) out += ' ';
        out += buf;
    }
    if (size > max_bytes) out += " ...";
    return out;
}

std::string bytes_str(uint64_t size) {
    std::string digits = std::to_string(size);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<size_t>(i), ",");
    return digits + " bytes";
}

// Days since 1970-01-01 to civil date (H. Hinnant's algorithm, valid for any year)
void civil_from_days(int64_t z, int64_t& y, unsigned& m, unsigned& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
}

// NTFS timestamps: 100 ns intervals since 1601-01-01 UTC
std::string filetime_str(uint64_t filetime) {
    if (filetime == 0) return "Not set";
    const int64_t seconds = static_cast<int64_t>(filetime / 10000000ULL) - 11644473600LL;
    const uint64_t fraction = filetime % 10000000ULL;
    int64_t days = seconds / 86400;
    int64_t rem = seconds % 86400;
    if (rem < 0) { rem += 86400; days--; }
    int64_t y; unsigned m, d;
    civil_from_days(days, y, m, d);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04lld-%02u-%02u %02lld:%02lld:%02lld.%07llu UTC",
                  static_cast<long long>(y), m, d, static_cast<long long>(rem / 3600),
                  static_cast<long long>((rem / 60) % 60), static_cast<long long>(rem % 60),
                  static_cast<unsigned long long>(fraction));
    return buf;
}

std::string guid_str(const uint8_t* p) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                  StructReader::u32(p), StructReader::u16(p + 4), StructReader::u16(p + 6),
                  p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15]);
    return buf;
}

std::string mft_ref_str(uint64_t reference) {
    return "Entry " + std::to_string(MFT_REF_ENTRY(reference)) + ", sequence " + std::to_string(MFT_REF_SEQ(reference));
}

std::string file_flags_str(uint32_t flags) {
    static const std::vector<std::pair<uint32_t, const char*>> names = {
        {STDINF_READONLY, "Read-only"}, {STDINF_HIDDEN, "Hidden"}, {STDINF_SYSTEM, "System"},
        {STDINF_ARCHIVE, "Archive"}, {STDINF_DEVICE, "Device"}, {STDINF_NORMAL, "Normal"},
        {STDINF_TEMPORARY, "Temporary"}, {STDINF_SPARSE_FILE, "Sparse"}, {STDINF_REPARSE_POINT, "Reparse point"},
        {STDINF_COMPRESSED, "Compressed"}, {STDINF_OFFLINE, "Offline"},
        {STDINF_NOT_CONTENT_INDEXED, "Not content indexed"}, {STDINF_ENCRYPTED, "Encrypted"},
        {0x10000000, "Directory"}, {0x20000000, "Index view"},
    };
    std::string decoded;
    for (const auto& [flag, name] : names) {
        if (flags & flag) decoded += (decoded.empty() ? "" : ", ") + std::string(name);
    }
    return hex(flags, 8) + (decoded.empty() ? "" : " (" + decoded + ")");
}

std::string namespace_str(uint8_t name_space) {
    switch (name_space) {
        case NAMESPACE_POSIX: return "POSIX";
        case NAMESPACE_WIN32: return "Win32";
        case NAMESPACE_DOS: return "DOS (8.3)";
        case NAMESPACE_WIN_DOS: return "Win32 & DOS";
        default: return "Unknown";
    }
}

std::string collation_str(uint32_t rule) {
    switch (rule) {
        case 0x00: return "Binary (0x00)";
        case 0x01: return "File name (0x01)";
        case 0x02: return "Unicode string (0x02)";
        case 0x10: return "Unsigned long (0x10)";
        case 0x11: return "SID (0x11)";
        case 0x12: return "Security hash (0x12)";
        case 0x13: return "Multiple unsigned longs (0x13)";
        default: return hex(rule);
    }
}

std::string volume_flags_str(uint16_t flags) {
    static const std::vector<std::pair<uint16_t, const char*>> names = {
        {VOL_DIRTY, "Dirty"}, {VOL_RESIZE_LOG, "Resize $LogFile"}, {VOL_UPGRADE_MOUNT, "Upgrade on mount"},
        {VOL_MOUNT_NT, "Mounted on NT4"}, {VOL_DELETE_USN, "Deleting USN"}, {VOL_REPAIR, "Repair object IDs"},
        {VOL_MOD_CHKDSK, "Modified by chkdsk"},
    };
    std::string decoded;
    for (const auto& [flag, name] : names) {
        if (flags & flag) decoded += (decoded.empty() ? "" : ", ") + std::string(name);
    }
    return hex(flags, 4) + (decoded.empty() ? "" : " (" + decoded + ")");
}

std::string index_entry_flags_str(uint32_t flags) {
    std::string out;
    if (flags & IDX_SUBNODE) out += "HAS CHILD";
    if (flags & IDX_LAST) out += std::string(out.empty() ? "" : " | ") + "LAST ENTRY";
    return out.empty() ? "NO FLAGS" : out;
}

AttributeSummary make_attribute_summary(FileSystemContext& context, const LocatedAttr& located) {
    const MFTAttr& attr = located.attr;
    AttributeSummary summary;
    summary.type_code = attr.header.type;
    summary.attr_id = attr.header.attr_id;
    summary.is_non_resident = attr.header.resident_flag != ATTR_RESIDENT;
    summary.type_name = get_attr_name(context, attr.header.type);
    summary.length = attr.header.length;
    summary.name_length = attr.header.name_length;
    summary.flags = attr.header.flags;
    summary.custom_name = attr.name;
    summary.data_size = summary.is_non_resident ? attr.content.non_resident_attr.actual_size
                                                : attr.content.resident_attr.size;
    summary.mft_entry = located.entry_number;
    return summary;
}

} // namespace

/***** Opening *****/

std::unique_ptr<NtfsHandler> NtfsHandler::open(const std::string& path, bool is_partition, std::string* error) {
    auto set_error = [&](const std::string& message) { if (error) *error = message; };

    std::string open_error;
    auto context = create_context(path, is_partition, &open_error);
    if (!context) {
        set_error(open_error);
        return nullptr;
    }
    return from_context(std::move(context), path, is_partition, error);
}

std::unique_ptr<NtfsHandler> NtfsHandler::open(std::unique_ptr<Reader> reader, const std::string& path,
                                               bool is_partition, std::string* error) {
    return from_context(create_context(std::move(reader)), path, is_partition, error);
}

std::unique_ptr<NtfsHandler> NtfsHandler::from_context(std::unique_ptr<FileSystemContext> context,
                                                       const std::string& path, bool is_partition,
                                                       std::string* error) {
    auto set_error = [&](const std::string& message) { if (error) *error = message; };
    if (!context) {
        set_error("Could not open '" + path + "'.");
        return nullptr;
    }
    if (identify_filesystem(*context) != FSType::FS_NTFS) {
        set_error("'" + path + "' is not an NTFS file system: its boot sector does not have the "
                  "\"NTFS    \" signature. NTFS Visualizer opens a partition or a partition image, "
                  "not a whole disk with a partition table (for example /dev/sdb1, not /dev/sdb).");
        return nullptr;
    }
    std::string init_error;
    if (!initialize(*context, &init_error)) {
        set_error("NTFS metadata could not be initialized: " + init_error);
        return nullptr;
    }

    std::unique_ptr<NtfsHandler> handler(new NtfsHandler());
    handler->context_ = std::move(context);
    handler->path_ = path;
    handler->is_partition_ = is_partition;

    // Whole-volume statistics are computed once (it reads all of $Bitmap)
    const auto& meta = std::get<NTFSImage>(handler->context_->metadata);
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
    return handler;
}

/***** Boot sector *****/

BootSectorInfo NtfsHandler::boot_sector_info() {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& meta = std::get<NTFSImage>(context_->metadata);
    const BootSector& bs = meta.boot_sector_info;
    BootSectorInfo info;

    const auto* raw = reinterpret_cast<const uint8_t*>(&bs);
    info.raw_bytes.assign(raw, raw + sizeof(BootSector));

    std::string oem(reinterpret_cast<const char*>(raw + 3), 8);
    char serial[40];
    std::snprintf(serial, sizeof(serial), "%016llX", static_cast<unsigned long long>(bs.serial_number));
    std::string serial_spaced;
    for (int i = 0; i < 16; i += 2) serial_spaced += (i ? " " : "") + std::string(serial + i, 2);

    const uint32_t sectors_per_cluster = decode_sectors_per_cluster(bs.sectors_x_cluster);
    auto record_size_str = [&](uint8_t raw_value, uint32_t decoded) {
        const int8_t value = static_cast<int8_t>(raw_value);
        std::string how = value < 0 ? "2^" + std::to_string(-value) + " bytes" : std::to_string(value) + " cluster(s)";
        return std::to_string(decoded) + " bytes (" + hex(raw_value, 2) + " = " + how + ")";
    };

    info.fields = {
        {"Jump Instruction", hex_bytes(bs.jump_instruction, 3), 0, 3},
        {"OEM ID", oem, 3, 8},
        {"Bytes Per Sector", std::to_string(bs.bytes_x_sector), 11, 2},
        {"Sectors Per Cluster", std::to_string(sectors_per_cluster) + " (cluster = " + bytes_str(meta.cluster_size) + ")", 13, 1},
        {"Reserved Sectors", std::to_string(bs.reserved_sectors), 14, 2},
        {"Media Descriptor", hex(bs.media_descriptor, 2), 21, 1},
        {"Total Sectors", std::to_string(bs.sectors_x_volume), 40, 8},
        {"MFT Cluster Number", std::to_string(bs.cluster_MFT_start), 48, 8},
        {"MFT Mirror Cluster Number", std::to_string(bs.cluster_MFTMirr_start), 56, 8},
        {"Size of MFT Entry", record_size_str(bs.entry_size, meta.entry_size), 64, 1},
        {"Size of Index Record", record_size_str(bs.index_size, meta.index_record_size), 68, 1},
        {"Serial Number", serial_spaced, 72, 8},
        {"Boot Signature", hex(bs.signature, 4), 510, 2},
    };
    return info;
}

/***** Data area *****/

DataAreaInfo NtfsHandler::data_area_info() {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_area_;
}

ClusterChunk NtfsHandler::cluster_chunk(uint64_t page) {
    std::lock_guard<std::mutex> lock(mutex_);
    ClusterStatus status = analyze_clusters(*context_, page);
    ClusterChunk chunk;
    chunk.start_cluster_index = status.start_cluster;
    chunk.statuses = std::move(status.clusters);
    for (auto s : chunk.statuses) {
        if (s == ClusterStatus::USED) chunk.used_clusters++;
        else if (s == ClusterStatus::BAD) chunk.bad_clusters++;
        else chunk.free_clusters++;
    }
    return chunk;
}

std::vector<uint8_t> NtfsHandler::raw_cluster_bytes(uint64_t cluster_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    return read_raw_cluster(*context_, cluster_number);
}

/***** MFT *****/

uint64_t NtfsHandler::mft_entry_count() {
    std::lock_guard<std::mutex> lock(mutex_);
    return ::mft_entry_count(*context_);
}

MFTEntrySummary NtfsHandler::build_summary(MFTEntry& entry) {
    MFTEntrySummary summary;
    summary.entry_number = entry.number;
    summary.is_directory = entry.header.flags & MFT_DIR;
    summary.base_entry = MFT_REF_ENTRY(entry.header.base_reference);
    summary.is_extension = summary.base_entry != 0;

    const std::vector<LocatedAttr> attrs = collect_all_attributes(*context_, entry);
    summary.file_name = get_file_name(*context_, attrs);

    summary.permissions = "N/A";
    for (const LocatedAttr& located : attrs) {
        if (located.attr.header.type == ATTR_STDINF && located.entry) {
            DataAttr data = read_data_attribute(*context_, *located.entry, located.attr);
            StandardInfoAttr stdinf;
            StructReader::from_bytes_flexible(stdinf, data.resident_data);
            summary.permissions = get_file_permissions_string(entry, stdinf);
            break;
        }
    }
    if (summary.permissions == "N/A" && summary.is_directory) summary.permissions = "Directory";

    for (const LocatedAttr& located : attrs) {
        summary.attributes.push_back(make_attribute_summary(*context_, located));
    }
    return summary;
}

std::pair<std::vector<MFTEntrySummary>, size_t> NtfsHandler::mft_entries_paginated(uint64_t start_entry, int count) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto [raw_entries, slots_checked] = read_entries(*context_, start_entry, count);
    std::vector<MFTEntrySummary> summaries;
    summaries.reserve(raw_entries.size());
    for (MFTEntry& entry : raw_entries) summaries.push_back(build_summary(entry));
    return {summaries, slots_checked};
}

std::optional<MFTEntrySummary> NtfsHandler::mft_entry_summary(uint64_t entry_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    MFTEntry entry = read_mft_entry(*context_, entry_number);
    if (!entry.valid) return std::nullopt;
    return build_summary(entry);
}

std::vector<uint8_t> NtfsHandler::raw_attribute_bytes(uint64_t mft_entry, uint32_t type, uint16_t attr_id,
                                                      uint64_t offset, uint64_t size) {
    std::lock_guard<std::mutex> lock(mutex_);
    MFTEntry entry = read_mft_entry(*context_, mft_entry);
    MFTAttr* attr = find_attribute(entry, type, attr_id);
    if (!attr) return {};

    DataAttr data;
    if (attr->header.resident_flag == ATTR_RESIDENT) {
        data = read_data_attribute(*context_, entry, *attr);
    } else {
        // A non-resident stream may continue in other entries ($ATTRIBUTE_LIST):
        // always rebuild it from the base entry
        const uint64_t base_number = MFT_REF_ENTRY(entry.header.base_reference);
        MFTEntry base = base_number ? read_mft_entry(*context_, base_number) : entry;
        bool found = false;
        if (base.valid) data = read_full_data_attribute(*context_, base, type, attr->name, &found);
        if (!found) data = read_data_attribute(*context_, entry, *attr);
    }
    return read_data_portion(*context_, data, offset, size);
}

std::vector<AttributeField> NtfsHandler::parse_fields(uint32_t type, const std::vector<uint8_t>& d) {
    std::vector<AttributeField> fields;
    const size_t n = d.size();
    auto has = [&](size_t offset, size_t size) { return offset + size <= n; };
    auto add = [&](const std::string& name, const std::string& value, uint32_t offset, uint32_t size, const std::string& desc) {
        if (has(offset, size)) fields.push_back({name, value, offset, size, desc});
    };
    auto u8 = [&](size_t o) -> uint64_t { return has(o, 1) ? d[o] : 0; };
    auto u16 = [&](size_t o) -> uint64_t { return has(o, 2) ? StructReader::u16(d.data() + o) : 0; };
    auto u32 = [&](size_t o) -> uint64_t { return has(o, 4) ? StructReader::u32(d.data() + o) : 0; };
    auto u64 = [&](size_t o) -> uint64_t { return has(o, 8) ? StructReader::u64(d.data() + o) : 0; };

    switch (type) {
    case ATTR_STDINF:
        add("creation_time", filetime_str(u64(0)), 0, 8, "Creation time");
        add("modified_time", filetime_str(u64(8)), 8, 8, "Last content modification time");
        add("mft_modified_time", filetime_str(u64(16)), 16, 8, "Last MFT entry modification time");
        add("accessed_time", filetime_str(u64(24)), 24, 8, "Last access time");
        add("dos_perms", file_flags_str(static_cast<uint32_t>(u32(32))), 32, 4, "DOS file permissions / flags");
        add("max_versions", std::to_string(u32(36)), 36, 4, "Maximum number of versions");
        add("version", std::to_string(u32(40)), 40, 4, "Version number");
        add("class_id", std::to_string(u32(44)), 44, 4, "Class ID");
        // NTFS 3.0+ fields (absent in 48-byte attributes)
        add("owner_id", std::to_string(u32(48)), 48, 4, "Owner ID (index into $Quota)");
        add("security_id", std::to_string(u32(52)), 52, 4, "Security ID (index into $Secure)");
        add("quota_charged", bytes_str(u64(56)), 56, 8, "Quota charged");
        add("usn", std::to_string(u64(64)), 64, 8, "Update Sequence Number ($UsnJrnl)");
        break;

    case ATTR_FILENAME: {
        add("parent_reference", mft_ref_str(u64(0)), 0, 8, "Parent directory MFT reference");
        add("creation_time", filetime_str(u64(8)), 8, 8, "Creation time");
        add("modified_time", filetime_str(u64(16)), 16, 8, "Last content modification time");
        add("mft_modified_time", filetime_str(u64(24)), 24, 8, "Last MFT entry modification time");
        add("accessed_time", filetime_str(u64(32)), 32, 8, "Last access time");
        add("alloc_size", bytes_str(u64(40)), 40, 8, "Allocated size of the file");
        add("real_size", bytes_str(u64(48)), 48, 8, "Real size of the file");
        add("flags", file_flags_str(static_cast<uint32_t>(u32(56))), 56, 4, "File flags");
        add("reparse_value", hex(u32(60), 8), 60, 4, "Reparse tag / extended attributes size");
        add("name_length", std::to_string(u8(64)) + " characters", 64, 1, "File name length (UTF-16 chars)");
        add("namespace", namespace_str(static_cast<uint8_t>(u8(65))), 65, 1, "File name namespace");
        const uint32_t name_bytes = static_cast<uint32_t>(u8(64)) * 2;
        if (has(66, name_bytes) && name_bytes > 0) {
            add("name", utf16le_to_utf8(d.data() + 66, name_bytes), 66, name_bytes, "File name (UTF-16LE)");
        }
        break;
    }

    case ATTR_VOLUME_NAME:
        if (n > 0) add("volume_name", utf16le_to_utf8(d.data(), n), 0, static_cast<uint32_t>(n), "Volume label (UTF-16LE)");
        break;

    case ATTR_VOLUME_INFO:
        add("reserved", hex_bytes(d.data(), std::min<size_t>(n, 8)), 0, 8, "Reserved (always zero)");
        add("major_version", std::to_string(u8(8)), 8, 1, "NTFS major version");
        add("minor_version", std::to_string(u8(9)), 9, 1, "NTFS minor version");
        add("flags", volume_flags_str(static_cast<uint16_t>(u16(10))), 10, 2, "Volume flags");
        break;

    case ATTR_OBJECTID:
        if (has(0, 16)) add("object_id", guid_str(d.data()), 0, 16, "Object ID (GUID)");
        if (has(16, 16)) add("birth_volume_id", guid_str(d.data() + 16), 16, 16, "Birth volume ID");
        if (has(32, 16)) add("birth_object_id", guid_str(d.data() + 32), 32, 16, "Birth object ID");
        if (has(48, 16)) add("domain_id", guid_str(d.data() + 48), 48, 16, "Domain ID");
        break;

    case ATTR_INDEX_ROOT: {
        const uint32_t indexed = static_cast<uint32_t>(u32(0));
        add("indexed_type", indexed ? hex(indexed, 2) + " (" + get_attr_name(*context_, indexed) + ")" : "0 (view index)",
            0, 4, "Attribute type stored in the index");
        add("collation_rule", collation_str(static_cast<uint32_t>(u32(4))), 4, 4, "How keys are sorted");
        add("record_size", bytes_str(u32(8)), 8, 4, "Size of each index record (INDX)");
        add("clusters_per_record", std::to_string(u8(12)), 12, 1, "Clusters per index record");
        add("node_start_offset", std::to_string(u32(16)), 16, 4, "Offset to first entry (from node header)");
        add("node_used_size", std::to_string(u32(20)), 20, 4, "Used size of the node");
        add("node_alloc_size", std::to_string(u32(24)), 24, 4, "Allocated size of the node");
        add("node_flags", u32(28) & IDX_NODE_CHILD ? "0x01 (has children in $INDEX_ALLOCATION)" : "0x00 (small index)",
            28, 4, "Node flags");
        break;
    }

    default:
        break;
    }
    return fields;
}

AttributeDetail NtfsHandler::parsed_attribute_detail(uint64_t /*entry_number*/, const AttributeSummary& attr) {
    AttributeDetail detail;
    detail.summary = attr;
    detail.total_size = attr.data_size;

    static const std::vector<uint32_t> parsed_types = {ATTR_STDINF, ATTR_FILENAME, ATTR_VOLUME_NAME,
                                                       ATTR_VOLUME_INFO, ATTR_OBJECTID, ATTR_INDEX_ROOT};
    if (std::find(parsed_types.begin(), parsed_types.end(), attr.type_code) == parsed_types.end()) return detail;

    // All these attributes are small and resident: read them whole
    std::vector<uint8_t> data = raw_attribute_bytes(attr.mft_entry, attr.type_code, attr.attr_id, 0, 64 * 1024);
    std::lock_guard<std::mutex> lock(mutex_);
    detail.fields = parse_fields(attr.type_code, data);
    detail.structured = !detail.fields.empty();
    return detail;
}

std::optional<MFTEntryLayout> NtfsHandler::mft_entry_layout(uint64_t entry_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    MFTEntry entry = read_mft_entry(*context_, entry_number);
    if (!entry.valid) return std::nullopt;

    const auto& meta = std::get<NTFSImage>(context_->metadata);
    MFTEntryLayout layout;
    layout.entry_number = entry_number;
    layout.header = entry.header;
    layout.entry_size = entry.header.alloc_size ? entry.header.alloc_size : meta.entry_size;
    layout.fixup_ok = entry.fixup_ok;
    layout.free_space_size = entry.free_space;

    uint32_t end = entry.header.first_attr_off;
    for (const MFTAttr& attr : entry.attrs) {
        AttributeLayout attr_layout;
        attr_layout.header = attr.header;
        attr_layout.offset = attr.offset;
        attr_layout.name = get_attr_name(*context_, attr.header.type);
        attr_layout.custom_name = attr.name;
        DataAttr data = read_data_attribute(*context_, entry, attr);
        attr_layout.content_size = data.logical_size;
        if (attr.header.resident_flag == ATTR_RESIDENT) {
            attr_layout.content_offset = attr.content.resident_attr.offset;
        } else {
            const NonResidentData& nr = attr.content.non_resident_attr;
            attr_layout.vcn_start = nr.VCN_start;
            attr_layout.vcn_end = nr.VCN_end;
            attr_layout.alloc_size = nr.alloc_size;
            attr_layout.init_size = nr.init_size;
            attr_layout.runlist_offset = nr.offset;
            attr_layout.content_size = nr.actual_size;
        }

        if (attr.header.type == ATTR_ATTR_LIST) {
            std::vector<uint8_t> raw = read_data_portion(*context_, data, 0, data.logical_size);
            for (const AttrListItem& item : get_attribute_list_attr(raw)) {
                const uint64_t ref = StructReader::u48(item.raw.file_reference);
                attr_layout.attribute_list.push_back({get_attr_name(*context_, item.raw.type), item.name, ref,
                                                      item.raw.seq_number, item.raw.id, item.raw.VCN});
            }
            attr_layout.type = SpecialDataType::ATTR_LIST;
            if (!data.is_resident) attr_layout.data_runs = data.runs;
        } else if (!data.is_resident) {
            attr_layout.type = SpecialDataType::DATA_RUNS;
            attr_layout.data_runs = data.runs;
        }
        end = attr.offset + attr.header.length;
        layout.attributes.push_back(std::move(attr_layout));
    }
    layout.end_marker_offset = end;
    return layout;
}

/***** Indexes *****/

std::unique_ptr<IndexTreeDisplayNode> NtfsHandler::index_tree(uint64_t entry_number, const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    IdxRoot root = get_index(*context_, entry_number, name);
    if (!root.found) return nullptr;

    const bool is_directory = root.head.type == ATTR_FILENAME;
    const std::string index_name = root.name.empty() ? "(unnamed)" : root.name;

    auto top = std::make_unique<IndexTreeDisplayNode>();
    top->type_name = "ROOT";
    top->display_text = "Index Root " + index_name;
    top->details = {
        {"Name", index_name},
        {"Indexed attribute", is_directory ? "FILE_NAME (0x30)" : (root.head.type ? hex(root.head.type, 2) : "None (view index)")},
        {"Collation Rule", collation_str(root.head.collation_rule)},
        {"Index record size", bytes_str(root.record_size)},
    };

    std::function<void(const IdxNode&, IndexTreeDisplayNode*, int)> add_node =
        [&](const IdxNode& node, IndexTreeDisplayNode* parent, int depth) {
        auto display = std::make_unique<IndexTreeDisplayNode>();
        display->type_name = "NODE";
        display->parent = parent;
        const size_t real_entries = std::count_if(node.entries.begin(), node.entries.end(),
                                                  [](const IdxEntry& e) { return !(e.head.flags & IDX_LAST) || e.head.length_stream; });
        display->display_text = node.is_root
            ? "Root node (" + std::to_string(real_entries) + " entries)"
            : "INDX @ VCN " + std::to_string(node.vcn) + " (" + std::to_string(real_entries) + " entries)";
        display->details = {
            {"Level", std::to_string(depth)},
            {"Location", node.is_root ? "Resident in $INDEX_ROOT (MFT entry)" : "$INDEX_ALLOCATION, byte " + std::to_string(node.record_offset)},
        };
        if (!node.is_root) display->details.push_back({"VCN", std::to_string(node.vcn)});
        display->details.push_back({"Start Offset", std::to_string(node.head.start_off)});
        display->details.push_back({"Used Size", bytes_str(node.head.end_used_off)});
        display->details.push_back({"Allocated Size", bytes_str(node.head.end_alloc_off)});
        display->details.push_back({"Flags", node.head.flags & IDX_NODE_CHILD ? "HAS CHILDREN (internal node)" : "NO FLAGS (leaf node)"});
        if (!node.error.empty()) display->details.push_back({"Warning", node.error});
        IndexTreeDisplayNode* node_ptr = display.get();
        parent->children.push_back(std::move(display));

        for (const IdxEntry& e : node.entries) {
            auto entry_node = std::make_unique<IndexTreeDisplayNode>();
            entry_node->type_name = "ENTRY";
            entry_node->parent = node_ptr;
            entry_node->entry_length = std::to_string(e.head.length_entry);
            entry_node->stream_length = std::to_string(e.head.length_stream) + " B";

            const bool is_end = (e.head.flags & IDX_LAST) && e.head.length_stream == 0;
            const uint64_t ref = StructReader::u48(e.head.file_ref) | (static_cast<uint64_t>(e.head.file_seq) << 48);
            entry_node->details = {
                {"Entry Length", std::to_string(e.head.length_entry)},
                {"Key Length", std::to_string(e.head.length_stream)},
                {"Flags", index_entry_flags_str(e.head.flags)},
            };

            if (is_end) {
                entry_node->display_text = e.child ? "End of node (child below)" : "End of node";
            } else if (is_directory) {
                FileNameAttr fn{};
                const std::string file_name = get_file_name_from_idxentry(e.content);
                StructReader::from_bytes(fn, e.content);
                entry_node->display_text = file_name + "  (Ref: " + std::to_string(MFT_REF_ENTRY(ref)) + ")";
                entry_node->details.push_back({"Name", file_name});
                entry_node->details.push_back({"File Reference", mft_ref_str(ref)});
                entry_node->file_reference = static_cast<int64_t>(MFT_REF_ENTRY(ref));
                entry_node->details.push_back({"Namespace", namespace_str(fn.name_space)});
                entry_node->details.push_back({"Parent", mft_ref_str(StructReader::u48(fn.parent_reference) |
                                                                      (static_cast<uint64_t>(fn.seq_number) << 48))});
                entry_node->details.push_back({"Real Size", bytes_str(fn.real_size)});
            } else {
                std::string key_text = hex_bytes(e.content.data(), e.content.size(), 16);
                if (root.name == "$SII" && e.content.size() >= 4) {
                    key_text = "Security ID " + std::to_string(StructReader::u32(e.content.data()));
                } else if (root.name == "$SDH" && e.content.size() >= 8) {
                    key_text = "Hash " + hex(StructReader::u32(e.content.data()), 8) + ", Security ID " +
                               std::to_string(StructReader::u32(e.content.data() + 4));
                } else if (root.name == "$O" && e.content.size() == 16) {
                    key_text = "Object ID " + guid_str(e.content.data());
                }
                entry_node->display_text = key_text;
                entry_node->details.push_back({"Key", hex_bytes(e.content.data(), e.content.size(), 64)});
                entry_node->details.push_back({"Data", hex_bytes(e.data.data(), e.data.size(), 64)});
            }
            if (e.head.flags & IDX_SUBNODE) entry_node->details.push_back({"Child VCN", std::to_string(e.child_vcn)});

            IndexTreeDisplayNode* entry_ptr = entry_node.get();
            node_ptr->children.push_back(std::move(entry_node));
            if (e.child) add_node(*e.child, entry_ptr, depth + 1);
        }
    };
    add_node(root.node, top.get(), 0);
    return top;
}

} // namespace logic
