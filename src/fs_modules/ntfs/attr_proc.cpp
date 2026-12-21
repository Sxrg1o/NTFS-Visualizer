#include "fs_analyzer/ntfs/attr_proc.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <sstream>

#include "fs_analyzer/ntfs/entry_proc.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/struct_reader.h"

namespace ntfs {

namespace {

// DOS permissions and their descriptions (ordered so the output is stable)
const std::vector<std::pair<uint32_t, const char*>> kDosPermFlags = {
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
    {STDINF_NOT_CONTENT_INDEXED, "Not-indexed"},
    {STDINF_ENCRYPTED, "Encrypted"},
};

// Priority of a $FILE_NAME namespace when choosing the name to display
int namespace_rank(uint8_t name_space) {
    switch (name_space) {
        case NAMESPACE_WIN32:
        case NAMESPACE_WIN_DOS: return 3;
        case NAMESPACE_POSIX: return 2;
        case NAMESPACE_DOS: return 1;   // 8.3 short name, last resort
        default: return 0;
    }
}

} // namespace

/*****  Data runs  *****/

uint64_t read_var_length_unsigned(const uint8_t* data, uint8_t size) {
    uint64_t result = 0;
    for (int i = size - 1; i >= 0; i--) {
        result = (result << 8) | data[i];
    }
    return result;
}

int64_t read_var_length_signed(const uint8_t* data, uint8_t size) {
    uint64_t result = read_var_length_unsigned(data, size);
    if (size > 0 && size < 8 && (data[size - 1] & 0x80)) {
        result |= ~0ULL << (size * 8);   // Sign extension
    }
    return static_cast<int64_t>(result);
}

std::vector<DataRun> decode_runlist(const uint8_t* data, size_t size, uint64_t vcn_start) {
    std::vector<DataRun> runs;
    size_t pos = 0;
    int64_t lcn = 0;
    uint64_t vcn = vcn_start;

    while (pos < size) {
        const uint8_t header = data[pos++];
        if (header == 0) break;   // End of the runlist

        // Low nibble: size of the length field; high nibble: size of the offset field
        const uint8_t length_size = header & 0x0F;
        const uint8_t offset_size = (header >> 4) & 0x0F;
        if (length_size == 0 || length_size > 8 || offset_size > 8) break;
        if (pos + length_size + offset_size > size) break;

        DataRun run;
        run.vcn_start = vcn;
        run.cluster_count = read_var_length_unsigned(data + pos, length_size);   // Lengths are unsigned
        pos += length_size;

        if (offset_size == 0) {
            run.is_sparse = true;      // No offset: sparse run (reads as zeros)
            run.cluster_offset = 0;
        } else {
            lcn += read_var_length_signed(data + pos, offset_size); // Offsets are relative and signed
            pos += offset_size;
            run.cluster_offset = lcn;
            run.is_sparse = false;
        }

        vcn += run.cluster_count;
        runs.push_back(run);
    }
    return runs;
}

uint64_t next_allocated_offset(const DataAttr& attr, uint64_t offset, uint64_t cluster_size) {
    if (attr.is_resident) return std::min(offset, attr.logical_size);
    for (const DataRun& run : attr.runs) {
        if (run.is_sparse) continue;
        const uint64_t start = run.vcn_start * cluster_size;
        const uint64_t end = start + run.cluster_count * cluster_size;
        if (end <= offset) continue;
        return std::min(std::max(start, offset), attr.logical_size);
    }
    return attr.logical_size;
}

/*****  Looking for attributes  *****/

MFTAttr* find_attribute(MFTEntry& entry, uint32_t type) {
    for (auto& attr : entry.attrs) {
        if (attr.header.type == type) return &attr;
    }
    return nullptr;
}

MFTAttr* find_attribute(MFTEntry& entry, uint32_t type, uint16_t attr_id) {
    for (auto& attr : entry.attrs) {
        if (attr.header.type == type && attr.header.attr_id == attr_id) return &attr;
    }
    return nullptr;
}

MFTAttr* find_attr_name(MFTEntry& entry, uint32_t type, const std::string& name) {
    for (auto& attr : entry.attrs) {
        if (attr.header.type == type && attr.name == name) return &attr;
    }
    return nullptr;
}

/*****  Reading attribute content  *****/

DataAttr read_data_attribute(FileSystemContext&, const MFTEntry& entry, const MFTAttr& attr) {
    DataAttr result;
    result.is_resident = attr.header.resident_flag == ATTR_RESIDENT;
    const size_t attr_end = std::min<size_t>(static_cast<size_t>(attr.offset) + attr.header.length, entry.raw.size());

    if (result.is_resident) {
        const auto& res = attr.content.resident_attr;
        const size_t start = static_cast<size_t>(attr.offset) + res.offset;
        size_t size = res.size;
        if (start > attr_end) size = 0;
        else size = std::min<size_t>(size, attr_end - start);

        result.resident_data.assign(entry.raw.begin() + static_cast<std::ptrdiff_t>(start),
                                    entry.raw.begin() + static_cast<std::ptrdiff_t>(start + size));
        result.logical_size = size;
        result.init_size = size;
        result.alloc_size = size;
    } else {
        const auto& non_res = attr.content.non_resident_attr;
        result.logical_size = non_res.actual_size;
        result.init_size = non_res.init_size;
        result.alloc_size = non_res.alloc_size;

        const size_t runlist_start = static_cast<size_t>(attr.offset) + non_res.offset;
        if (runlist_start < attr_end) {
            result.runs = decode_runlist(entry.raw.data() + runlist_start, attr_end - runlist_start, non_res.VCN_start);
        }
    }
    return result;
}

std::vector<uint8_t> read_data_portion(FileSystemContext& context, const DataAttr& attr, uint64_t offset, uint64_t size) {
    std::vector<uint8_t> result;
    if (offset >= attr.logical_size) return result;
    const uint64_t real_size = std::min<uint64_t>(size, attr.logical_size - offset);
    result.assign(static_cast<size_t>(real_size), 0);   // Gaps and sparse runs stay zero

    if (attr.is_resident) {
        if (offset < attr.resident_data.size()) {
            const uint64_t n = std::min<uint64_t>(real_size, attr.resident_data.size() - offset);
            std::copy_n(attr.resident_data.begin() + static_cast<std::ptrdiff_t>(offset), n, result.begin());
        }
        return result;
    }

    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    const uint64_t cluster_size = image_meta.cluster_size;
    const uint64_t end = offset + real_size;
    // Data past the initialized size is undefined on disk and must read as zeros
    const uint64_t readable_end = std::min(end, attr.init_size);

    for (const auto& run : attr.runs) {
        const uint64_t run_start = run.vcn_start * cluster_size;
        const uint64_t run_end = run_start + run.cluster_count * cluster_size;
        if (run_end <= offset) continue;
        if (run_start >= readable_end) break;

        const uint64_t from = std::max(offset, run_start);
        const uint64_t to = std::min(readable_end, run_end);
        if (from >= to || run.is_sparse) continue;

        const uint64_t disk_offset = static_cast<uint64_t>(run.cluster_offset) * cluster_size + (from - run_start);
        context.reader->read_at(disk_offset, result.data() + (from - offset), static_cast<size_t>(to - from));
    }

    return result;
}

/*****  $ATTRIBUTE_LIST  *****/

std::vector<AttrListItem> get_attribute_list_attr(const std::vector<uint8_t>& raw_content) {
    std::vector<AttrListItem> entries;
    size_t offset = 0;
    while (offset + sizeof(AttrListAttr) <= raw_content.size()) {
        AttrListItem item;
        StructReader::from_bytes(item.raw, raw_content, offset);
        if (item.raw.length < sizeof(AttrListAttr) || offset + item.raw.length > raw_content.size()) break;

        if (item.raw.name_length > 0) {
            const size_t name_start = offset + item.raw.name_off;
            const size_t name_bytes = static_cast<size_t>(item.raw.name_length) * 2;
            if (name_start + name_bytes <= offset + item.raw.length) {
                item.name = utils::utf16le_to_utf8(raw_content.data() + name_start, name_bytes);
            }
        }
        item.offset = static_cast<uint32_t>(offset);
        entries.push_back(item);
        offset += item.raw.length;
    }
    return entries;
}

static std::vector<AttrListItem> read_attribute_list(FileSystemContext& context, MFTEntry& entry) {
    MFTAttr* list_attr = find_attribute(entry, ATTR_ATTR_LIST);
    if (!list_attr) return {};
    DataAttr list_data = read_data_attribute(context, entry, *list_attr);
    return get_attribute_list_attr(read_data_portion(context, list_data, 0, list_data.logical_size));
}

// Loads (once) the MFT entries referenced by an attribute list
class EntryCache {
public:
    EntryCache(FileSystemContext& context, const MFTEntry& base)
        : context_(context), base_(std::make_shared<MFTEntry>(base)) {}

    std::shared_ptr<const MFTEntry> get(uint64_t number) {
        if (number == base_->number) return base_;
        auto it = cache_.find(number);
        if (it != cache_.end()) return it->second;
        auto entry = std::make_shared<MFTEntry>(read_mft_entry(context_, number));
        if (!entry->valid) entry.reset();
        cache_[number] = entry;
        return entry;
    }
    std::shared_ptr<const MFTEntry> base() const { return base_; }

private:
    FileSystemContext& context_;
    std::shared_ptr<MFTEntry> base_;
    std::map<uint64_t, std::shared_ptr<MFTEntry>> cache_;
};

DataAttr read_full_data_attribute(FileSystemContext& context, MFTEntry& entry, uint32_t type,
                                  const std::string& name, bool* found) {
    if (found) *found = false;
    const std::vector<AttrListItem> list = read_attribute_list(context, entry);

    if (!list.empty()) {
        EntryCache cache(context, entry);
        std::vector<std::pair<std::shared_ptr<const MFTEntry>, const MFTAttr*>> segments;
        std::set<std::pair<uint64_t, uint32_t>> seen;

        for (const AttrListItem& item : list) {
            if (item.raw.type != type || item.name != name) continue;
            const uint64_t ref = StructReader::u48(item.raw.file_reference);
            auto holder = cache.get(ref);
            if (!holder) continue;
            for (const MFTAttr& attr : holder->attrs) {
                if (attr.header.type != type || attr.name != name || attr.header.attr_id != item.raw.id) continue;
                if (!seen.insert({ref, attr.offset}).second) continue;
                segments.emplace_back(holder, &attr);
            }
        }

        if (!segments.empty()) {
            if (found) *found = true;
            std::sort(segments.begin(), segments.end(), [](const auto& a, const auto& b) {
                const uint64_t va = a.second->header.resident_flag ? a.second->content.non_resident_attr.VCN_start : 0;
                const uint64_t vb = b.second->header.resident_flag ? b.second->content.non_resident_attr.VCN_start : 0;
                return va < vb;
            });

            DataAttr merged = read_data_attribute(context, *segments.front().first, *segments.front().second);
            if (merged.is_resident) return merged;
            for (size_t i = 1; i < segments.size(); i++) {
                DataAttr part = read_data_attribute(context, *segments[i].first, *segments[i].second);
                merged.runs.insert(merged.runs.end(), part.runs.begin(), part.runs.end());
            }
            return merged;
        }
    }

    MFTAttr* attr = find_attr_name(entry, type, name);
    if (!attr) return {};
    if (found) *found = true;
    return read_data_attribute(context, entry, *attr);
}

std::vector<LocatedAttr> collect_all_attributes(FileSystemContext& context, MFTEntry& base) {
    std::vector<LocatedAttr> result;
    EntryCache cache(context, base);
    std::set<std::pair<uint64_t, uint32_t>> added;

    auto add = [&](const std::shared_ptr<const MFTEntry>& holder, const MFTAttr& attr) {
        if (!added.insert({holder->number, attr.offset}).second) return;
        result.push_back(LocatedAttr{holder->number, attr, holder});
    };

    const std::vector<AttrListItem> list = read_attribute_list(context, base);
    if (MFTAttr* list_attr = find_attribute(base, ATTR_ATTR_LIST)) add(cache.base(), *list_attr);

    for (const AttrListItem& item : list) {
        auto holder = cache.get(StructReader::u48(item.raw.file_reference));
        if (!holder) continue;
        for (const MFTAttr& attr : holder->attrs) {
            if (attr.header.type == item.raw.type && attr.header.attr_id == item.raw.id) {
                add(holder, attr);
                break;
            }
        }
    }

    // Attributes of the base entry not referenced by the list (or no list at all)
    for (const MFTAttr& attr : cache.base()->attrs) add(cache.base(), attr);

    std::stable_sort(result.begin(), result.end(), [](const LocatedAttr& a, const LocatedAttr& b) {
        return a.attr.header.type < b.attr.header.type;
    });
    return result;
}

/***** Security Descriptor *****/

static std::optional<Sid> parse_sid(const std::vector<uint8_t>& bytes, size_t offset, size_t end) {
    if (offset > end || end > bytes.size()) return std::nullopt;

    SIDHead head;
    if(!StructReader::from_bytes(head, bytes.data(), end, offset)) return std::nullopt;

    size_t sub_off = offset + sizeof(SIDHead);
    size_t sub_bytes = static_cast<size_t>(head.sub_authority_count) * sizeof(uint32_t);
    if (end - sub_off < sub_bytes) return std::nullopt;

    Sid sid;
    sid.revision = head.revision;
    for (int i = 0; i < 6; ++i) sid.authority = (sid.authority << 8) | head.authority[i];
    sid.sub_authorities.reserve(head.sub_authority_count);
    for (uint8_t i = 0; i < head.sub_authority_count; ++i) {
        sid.sub_authorities.push_back(StructReader::u32(bytes.data() + sub_off + i * sizeof(uint32_t)));
    }
    return sid;
}

bool ace_has_mask_and_sid(uint8_t type) {
    switch (type) {
        case ACE_ALLOWED: case ACE_DENIED: case ACE_AUDIT: case ACE_ALARM:
        case ACE_ALLOWED_CALLBACK: case ACE_DENIED_CALLBACK: case ACE_AUDIT_CALLBACK: case ACE_ALARM_CALLBACK:
        case ACE_MANDATORY_LABEL: case ACE_RESOURCE_ATTRIBUTE: case ACE_SCOPED_POLICY:
            return true;
        default:
            return false;
    }
}

static std::optional<std::vector<Ace>> parse_acl(const std::vector<uint8_t>& bytes, size_t offset) {
    ACLHead head;
    if (!StructReader::from_bytes(head, bytes, offset)) return std::nullopt;
    if (head.size < sizeof(ACLHead) || head.size > bytes.size() - offset) return std::nullopt;

    size_t acl_end = offset + head.size;
    size_t ace_off = offset + sizeof(ACLHead);
    std::vector<Ace> aces;
    aces.reserve(head.ace_count);

    for (uint16_t i = 0; i < head.ace_count; ++i) {
        ACEHead ace_head;
        if (!StructReader::from_bytes(ace_head, bytes.data(), acl_end, ace_off)) break;
        if (ace_head.size < sizeof(ACEHead) || ace_head.size > acl_end - ace_off) break;
        
        size_t ace_end = ace_off + ace_head.size;
        if (ace_has_mask_and_sid(ace_head.type)) {
            constexpr size_t mask_off = sizeof(ACEHead);
            constexpr size_t sid_off = sizeof(ACEHead) + sizeof(uint32_t);
            if (ace_head.size >= sid_off) {
                if (auto sid = parse_sid(bytes, ace_off + sid_off, ace_end)) {
                    Ace ace;
                    ace.type = ace_head.type;
                    ace.flags = ace_head.flags;
                    ace.mask = StructReader::u32(bytes.data() + ace_off + mask_off);
                    ace.sid = std::move(*sid);
                    aces.push_back(std::move(ace));
                }
            }
        }
        ace_off = ace_end;

    }
    return aces;
}

std::optional<SecurityDescriptor> parse_security_descriptor(const std::vector<uint8_t>& bytes, size_t base) {
    if (base > bytes.size()) return std::nullopt;

    SecurityDescHead header;
    if (!StructReader::from_bytes(header, bytes, base)) return std::nullopt;

    SecurityDescriptor sd;
    sd.control = header.control;

    if (header.owner_offset != 0 && header.owner_offset <= bytes.size() - base) {
        sd.owner = parse_sid(bytes, base + header.owner_offset, bytes.size());
    }
    if (header.group_offset != 0 && header.group_offset <= bytes.size() - base) {
        sd.group = parse_sid(bytes, base + header.group_offset, bytes.size());
    }
    if ((header.control & SD_DACL_PRESENT) && header.dacl_offset != 0 && header.dacl_offset <= bytes.size() - base) {
        sd.dacl = parse_acl(bytes, base + header.dacl_offset);
    }
    if ((header.control & SD_SACL_PRESENT) && header.sacl_offset != 0 && header.sacl_offset <= bytes.size() - base) {
        sd.sacl = parse_acl(bytes, base + header.sacl_offset);
    }
    return sd;
}

std::optional<SecurityDescriptor> get_security_descriptor(FileSystemContext& context, MFTEntry& entry) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    uint32_t security_id = 0;
    if (MFTAttr* stdinf_attr = find_attribute(entry, ATTR_STDINF)) {
        DataAttr stdinf_data = read_data_attribute(context, entry, *stdinf_attr);
        StandardInfoAttr stdinf;
        StructReader::from_bytes_flexible(stdinf, stdinf_data.resident_data);
        security_id = stdinf.security_id;
    }
    
    if (security_id != 0) {
        if (auto it = image_meta.security_tree.find(security_id); it != image_meta.security_tree.end()) {
            ntfs::SDSEntryHead& sds_entry = it->second;
            std::vector<uint8_t> stream = read_data_portion(context, image_meta.security_descriptors, sds_entry.offset, sds_entry.size);
            return parse_security_descriptor(stream, sizeof(SDSEntryHead));
        }
    }

    bool found = false;
    DataAttr security_data = read_full_data_attribute(context, entry, ATTR_SECURITY_DESC, "", &found);
    if (!found) return std::nullopt;
    std::vector<uint8_t> sec_stream = read_data_portion(context, security_data, 0, security_data.logical_size);
    return parse_security_descriptor(sec_stream, 0);
}

/***** UsnJrnl *****/

std::vector<UsnRecord> get_usnjrnl_entries(FileSystemContext& context, uint64_t offset, uint64_t size) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    const DataAttr& journal = image_meta.j_usnjrnl;
    std::vector<UsnRecord> records;

    const std::vector<uint8_t> buffer = read_data_portion(context, journal, offset, size + USN_MAX_RECORD);
    size_t pos = 0;
    while (pos < size && pos + sizeof(UsnRecordHead) <= buffer.size()) {
        UsnRecordHead head;
        StructReader::from_bytes(head, buffer, pos);

        const bool valid = head.length >= sizeof(UsnRecordHead) && head.length <= USN_MAX_RECORD &&
            head.length % 8 == 0 && head.length <= buffer.size() - pos && head.major_version == 2;
        if (!valid) {
            pos += 8;
            continue;
        }

        UsnRecord record;
        record.head = head;
        record.offset = offset + pos;
        if (head.name_offset >= sizeof(UsnRecordHead) && head.name_offset + head.name_length <= head.length) {
            record.name = utils::utf16le_to_utf8(buffer.data() + pos + head.name_offset, head.name_length);
        }
        records.push_back(std::move(record));
        pos += head.length;
    }
    return records;
}

/*****  Names  *****/

std::string get_file_name(FileSystemContext& context, const std::vector<LocatedAttr>& attrs) {
    std::string best_name;
    int best_rank = -1;

    for (const LocatedAttr& located : attrs) {
        if (located.attr.header.type != ATTR_FILENAME || !located.entry) continue;
        DataAttr data = read_data_attribute(context, *located.entry, located.attr);
        if (!data.is_resident) continue;   // $FILE_NAME is always resident

        FileNameAttr file_name;
        if (!StructReader::from_bytes(file_name, data.resident_data)) continue;
        const size_t name_bytes = static_cast<size_t>(file_name.name_length) * 2;
        if (sizeof(FileNameAttr) + name_bytes > data.resident_data.size()) continue;

        const int rank = namespace_rank(file_name.name_space);
        if (rank > best_rank) {
            best_rank = rank;
            best_name = utils::utf16le_to_utf8(data.resident_data.data() + sizeof(FileNameAttr), name_bytes);
        }
    }
    return best_name;
}

std::string get_file_name(FileSystemContext& context, MFTEntry& entry) {
    return get_file_name(context, collect_all_attributes(context, entry));
}

// Getting the name of an attribute type based on $AttrDef
std::string get_attr_name(FileSystemContext& context, uint32_t type) {
    auto& image_meta = std::get<NTFSImage>(context.metadata);
    auto it = image_meta.attribute_definitions.find(type);
    if (it != image_meta.attribute_definitions.end()) {
        return it->second.name;
    }
    std::stringstream ss;
    ss << "0x" << std::hex << std::uppercase << type;
    return ss.str();
}

// Getting a string with the file permissions based on the DOS permissions
std::string get_file_permissions_string(const MFTEntry& entry, const StandardInfoAttr& stdinf) {
    std::string result;
    for (const auto& [flag, name] : kDosPermFlags) {
        if (stdinf.dos_perms & flag) {
            if (!result.empty()) result += " ";
            result += name;
        }
    }
    if (entry.header.flags & MFT_DIR) {
        if (!result.empty()) result += " ";
        result += "Directory";
    }
    return result.empty() ? "None" : result;
}

std::string get_attr_custom_name(const MFTAttr& attr) {
    return attr.name;
}

} // namespace ntfs
