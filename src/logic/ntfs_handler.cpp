#include "logic/ntfs_handler.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <unordered_map>

#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/utils/error.h"
#include "fs_analyzer/ntfs/attr_proc.h"
#include "fs_analyzer/ntfs/boot_proc.h"
#include "fs_analyzer/ntfs/cluster_proc.h"
#include "fs_analyzer/ntfs/entry_proc.h"
#include "fs_analyzer/ntfs/idx_proc.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/struct_reader.h"
#include "logic/format.h"

using namespace ntfs;
using namespace logic::text;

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

// NTFS timestamps: 100 ns intervals since 1601-01-01 UTC
std::string filetime_str(uint64_t filetime) {
    if (filetime == 0) return "Not set";
    const int64_t seconds = static_cast<int64_t>(filetime / 10000000ULL) - 11644473600LL;
    char fraction[16];
    std::snprintf(fraction, sizeof(fraction), ".%07llu", static_cast<unsigned long long>(filetime % 10000000ULL));
    return datetime_str(seconds) + fraction + " UTC";
}

std::string mft_ref_str(uint64_t reference) {
    return "Entry " + std::to_string(mft_ref_entry(reference)) + ", sequence " + std::to_string(mft_ref_seq(reference));
}

std::string file_flags_str(uint32_t flags) {
    static const FlagNames names = {
        {STDINF_READONLY, "Read-only"}, {STDINF_HIDDEN, "Hidden"}, {STDINF_SYSTEM, "System"},
        {STDINF_ARCHIVE, "Archive"}, {STDINF_DEVICE, "Device"}, {STDINF_NORMAL, "Normal"},
        {STDINF_TEMPORARY, "Temporary"}, {STDINF_SPARSE_FILE, "Sparse"}, {STDINF_REPARSE_POINT, "Reparse point"},
        {STDINF_COMPRESSED, "Compressed"}, {STDINF_OFFLINE, "Offline"},
        {STDINF_NOT_CONTENT_INDEXED, "Not content indexed"}, {STDINF_ENCRYPTED, "Encrypted"},
        {0x8000, "Integrity stream"}, {0x10000, "Virtual"}, {0x20000, "No scrub data"},
        {0x10000000, "Directory"}, {0x20000000, "Index view"},
    };
    return flags_str(flags, 8, names);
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
    static const FlagNames names = {
        {VOL_DIRTY, "Dirty"}, {VOL_RESIZE_LOG, "Resize $LogFile"}, {VOL_UPGRADE_MOUNT, "Upgrade on mount"},
        {VOL_MOUNT_NT, "Mounted on NT4"}, {VOL_DELETE_USN, "Deleting USN"}, {VOL_REPAIR, "Repair object IDs"},
        {VOL_MOD_CHKDSK, "Modified by chkdsk"},
    };
    return flags_str(flags, 4, names);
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

/***** Security descriptor helpers *****/

std::string ace_type_str(uint8_t type) {
    switch (type) {
        case ACE_ALLOWED: return "Allow";
        case ACE_DENIED: return "Deny";
        case ACE_AUDIT: return "Audit";
        case ACE_ALARM: return "Alarm";
        case ACE_ALLOWED_OBJECT: return "Allow (object)";
        case ACE_DENIED_OBJECT: return "Deny (object)";
        case ACE_AUDIT_OBJECT: return "Audit (object)";
        case ACE_ALARM_OBJECT: return "Alarm (object)";
        case ACE_ALLOWED_CALLBACK: return "Allow (conditional)";
        case ACE_DENIED_CALLBACK: return "Deny (conditional)";
        case ACE_AUDIT_CALLBACK: return "Audit (conditional)";
        case ACE_ALARM_CALLBACK: return "Alarm (conditional)";
        case ACE_MANDATORY_LABEL: return "Integrity label";
        case ACE_RESOURCE_ATTRIBUTE: return "Resource attribute";
        case ACE_SCOPED_POLICY: return "Central policy";
        default: return "Unknown (" + hex(type, 2) + ")";
    }
}

std::string ace_flags_str(uint8_t flags) {
    static const FlagNames names = {
        {0x01, "Files"}, {0x02, "Subfolders"}, {0x04, "One level only"}, {0x08, "Inherit only"},
        {0x10, "Inherited"}, {0x40, "Audit success"}, {0x80, "Audit failure"},
    };
    return flags_str(flags, 2, names);
}

std::string control_str(uint16_t control) {
    static const FlagNames names = {
        {0x0001, "Owner defaulted"}, {0x0002, "Group defaulted"}, {SD_DACL_PRESENT, "DACL present"},
        {0x0008, "DACL defaulted"}, {SD_SACL_PRESENT, "SACL present"}, {0x0020, "SACL defaulted"},
        {0x0100, "DACL inherit required"}, {0x0200, "SACL inherit required"},
        {0x0400, "DACL auto-inherited"}, {0x0800, "SACL auto-inherited"},
        {0x1000, "DACL protected"}, {0x2000, "SACL protected"},
        {0x4000, "RM control valid"}, {0x8000, "Self-relative"},
    };
    return flags_str(control, 4, names);
}

std::string access_str(uint32_t mask) {
    switch (mask) {
        case 0x001F01FF: case 0x10000000: return "Full control";
        case 0x001301BF: case 0xE0010000: return "Modify";
        case 0x001200A9: case 0xA0000000: return "Read & execute";
        case 0x0012019F: return "Read & write";
        case 0x00120089: case 0x80000000: return "Read";
        case 0x00120116: case 0x40000000: return "Write";
        case 0: return "None";
        default: return "Special";
    }
}

// Some bits mean something else in a directory
std::string rights_str(uint32_t mask, bool is_directory) {
    const FlagNames names = {
        {0x00000001, is_directory ? "List folder" : "Read data"},
        {0x00000002, is_directory ? "Create files" : "Write data"},
        {0x00000004, is_directory ? "Create folders" : "Append data"},
        {0x00000008, "Read extended attributes"}, {0x00000010, "Write extended attributes"},
        {0x00000020, is_directory ? "Traverse" : "Execute"},
        {0x00000040, "Delete children"}, {0x00000080, "Read attributes"}, {0x00000100, "Write attributes"},
        {0x00010000, "Delete"}, {0x00020000, "Read permissions"}, {0x00040000, "Change permissions"},
        {0x00080000, "Take ownership"}, {0x00100000, "Synchronize"}, {0x01000000, "Access SACL"},
        {0x10000000, "Generic all"}, {0x20000000, "Generic execute"},
        {0x40000000, "Generic write"}, {0x80000000, "Generic read"},
    };
    return flags_str(mask, 8, names);
}

std::string label_policy_str(uint32_t mask) {
    static const FlagNames names = {{0x1, "No write up"}, {0x2, "No read up"}, {0x4, "No execute up"}};
    return flags_str(mask, 8, names);
}

std::string sid_str(const Sid& sid) {
    std::string text = "S-" + std::to_string(sid.revision) + "-" +
                       (sid.authority >> 32 ? hex(sid.authority, 12) : std::to_string(sid.authority));
    for (uint32_t sub_authority : sid.sub_authorities) text += "-" + std::to_string(sub_authority);
    return text;
}

std::string sid_name(const std::string& sid) {
    static const std::unordered_map<std::string, std::string> names = {
        {"S-1-0-0", "Nobody"}, {"S-1-1-0", "Everyone"}, {"S-1-2-0", "Local"},
        {"S-1-3-0", "Creator owner"}, {"S-1-3-1", "Creator group"}, {"S-1-3-4", "Owner rights"},
        {"S-1-5-2", "Network"}, {"S-1-5-4", "Interactive"}, {"S-1-5-6", "Service"},
        {"S-1-5-7", "Anonymous"}, {"S-1-5-11", "Authenticated users"}, {"S-1-5-18", "SYSTEM"},
        {"S-1-5-19", "Local service"}, {"S-1-5-20", "Network service"},
        {"S-1-5-32-544", "Administrators"}, {"S-1-5-32-545", "Users"}, {"S-1-5-32-546", "Guests"},
        {"S-1-5-32-547", "Power users"}, {"S-1-5-32-551", "Backup operators"},
        {"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464", "TrustedInstaller"},
        {"S-1-15-2-1", "All application packages"}, {"S-1-15-2-2", "All restricted application packages"},
        {"S-1-16-0", "Untrusted integrity"}, {"S-1-16-4096", "Low integrity"},
        {"S-1-16-8192", "Medium integrity"}, {"S-1-16-12288", "High integrity"},
        {"S-1-16-16384", "System integrity"},
    };
    if (const auto it = names.find(sid); it != names.end()) return it->second;

    // S-1-5-21-<computer or domain>-<RID>: the name of a user is not stored in the volume
    if (sid.rfind("S-1-5-21-", 0) == 0) {
        const std::string rid = sid.substr(sid.rfind('-') + 1);
        if (rid == "500") return "Administrator";
        if (rid == "501") return "Guest";
        return "User or group " + rid;
    }
    return "";
}

AccountDetail account(const Sid& sid) {
    const std::string text = sid_str(sid);
    return {text, sid_name(text)};
}

std::string account_str(const AccountDetail& account) {
    return account.name.empty() ? account.sid : account.name + " (" + account.sid + ")";
}

std::string applies_to_str(uint8_t flags, bool is_directory) {
    const bool files = flags & 0x01, folders = flags & 0x02, inherit_only = flags & 0x08;
    if (!is_directory) return inherit_only ? "Nothing (inherit only)" : "This file";
    std::string text;
    if (!files && !folders) return inherit_only ? "Nothing (inherit only)" : "This folder only";
    if (inherit_only) text = files && folders ? "Subfolders and files only" : folders ? "Subfolders only" : "Files only";
    else text = files && folders ? "This folder, subfolders and files" : folders ? "This folder and subfolders"
                                                                                  : "This folder and files";
    if (flags & 0x04) text += " (one level)";
    return text;
}

AclDetail describe_acl(const std::vector<Ace>& acl, bool is_directory) {
    AclDetail detail;
    detail.present = true;
    for (const Ace& ace : acl) {
        const bool is_label = ace.type == ACE_MANDATORY_LABEL;
        AceDetail entry;
        entry.type = ace_type_str(ace.type);
        entry.account = account(ace.sid);
        entry.access = is_label ? "Policy" : access_str(ace.mask);
        entry.rights = is_label ? label_policy_str(ace.mask) : rights_str(ace.mask, is_directory);
        entry.flags = ace_flags_str(ace.flags);
        entry.applies_to = applies_to_str(ace.flags, is_directory);
        entry.inherited = ace.flags & 0x10;
        detail.entries.push_back(std::move(entry));
    }
    return detail;
}

SecurityDetail describe_security(const SecurityDescriptor& descriptor, bool is_directory) {
    SecurityDetail detail;
    detail.control = control_str(descriptor.control);
    if (descriptor.owner) detail.owner = account(*descriptor.owner);
    if (descriptor.group) detail.group = account(*descriptor.group);

    if (descriptor.dacl) detail.dacl = describe_acl(*descriptor.dacl, is_directory);
    if (!detail.dacl.present) detail.dacl.note = "No DACL: everyone has full access";
    else if (detail.dacl.entries.empty()) detail.dacl.note = "Empty DACL: nobody has access";

    if (descriptor.sacl) detail.sacl = describe_acl(*descriptor.sacl, is_directory);
    if (detail.sacl.entries.empty()) detail.sacl.note = "Nothing is audited";
    return detail;
}

void add_descriptor_fields(std::vector<AttributeField>& fields, const std::vector<uint8_t>& d, size_t base,
                           uint64_t shift) {
    const size_t first = fields.size();
    std::string group;
    auto has = [&](size_t offset, size_t size) { return offset <= d.size() && size <= d.size() - offset; };
    auto add = [&](const std::string& name, const std::string& value, size_t offset, size_t size, const std::string& desc) {
        if (has(offset, size)) {
            fields.push_back({name, value, static_cast<uint32_t>(offset + shift), static_cast<uint32_t>(size), desc, group});
        }
    };
    auto u16 = [&](size_t o) -> uint32_t { return has(o, 2) ? StructReader::u16(d.data() + o) : 0; };
    auto u32 = [&](size_t o) -> uint32_t { return has(o, 4) ? StructReader::u32(d.data() + o) : 0; };

    // Sub-authorities past `end` are left out
    auto sid_at = [&](size_t o, size_t end) {
        Sid sid;
        if (!has(o, sizeof(SIDHead))) return sid;
        sid.revision = d[o];
        for (size_t i = 0; i < 6; i++) sid.authority = (sid.authority << 8) | d[o + 2 + i];
        for (size_t i = 0, sub = o + 8; i < d[o + 1] && sub + 4 <= end && has(sub, 4); i++, sub += 4) {
            sid.sub_authorities.push_back(u32(sub));
        }
        return sid;
    };
    auto add_sid = [&](size_t o, const Sid& sid) {
        add("sid_revision", std::to_string(sid.revision), o, 1, "SID revision");
        add("sub_authority_count", std::to_string(has(o + 1, 1) ? d[o + 1] : 0), o + 1, 1, "Number of sub-authorities");
        add("authority", std::to_string(sid.authority), o + 2, 6, "Identifier authority (big-endian)");
        for (size_t i = 0; i < sid.sub_authorities.size(); i++) {
            const bool last = i + 1 == sid.sub_authorities.size();
            add("sub_authority[" + std::to_string(i) + "]", std::to_string(sid.sub_authorities[i]), o + 8 + 4 * i, 4,
                last && sid.sub_authorities.size() > 1 ? "Relative ID (RID)" : "Sub-authority");
        }
    };
    auto add_acl = [&](const std::string& label, size_t o) {
        if (!has(o, sizeof(ACLHead))) return;
        const size_t size = u16(o + 2), count = u16(o + 4);
        group = label + " header";
        add("acl_revision", std::to_string(d[o]), o, 1, "ACL revision");
        add("padding", hex(d[o + 1], 2), o + 1, 1, "Unused");
        add("acl_size", bytes_str(size), o + 2, 2, "Size of the list, header included");
        add("ace_count", std::to_string(count), o + 4, 2, "Number of ACEs");
        add("padding", hex(u16(o + 6), 4), o + 6, 2, "Unused");

        const size_t end = std::min(d.size(), o + size);
        size_t a = o + sizeof(ACLHead);
        for (size_t i = 0; i < count && a + sizeof(ACEHead) <= end; i++) {
            const uint8_t type = d[a];
            const size_t ace_size = u16(a + 2);
            if (ace_size < sizeof(ACEHead) || ace_size > end - a) break;
            const size_t sid_off = a + sizeof(ACEHead) + 4;
            const bool simple = ace_has_mask_and_sid(type) && ace_size >= sid_off - a + sizeof(SIDHead);
            const Sid sid = simple ? sid_at(sid_off, a + ace_size) : Sid{};

            group = label + " ACE " + std::to_string(i + 1) + ": " + ace_type_str(type);
            if (simple) group += " · " + account_str(account(sid));
            add("ace_type", ace_type_str(type), a, 1, "ACE type");
            add("ace_flags", ace_flags_str(d[a + 1]), a + 1, 1, "Inheritance and audit flags");
            add("ace_size", bytes_str(ace_size), a + 2, 2, "Size of the ACE, header included");
            if (simple) {
                const uint32_t mask = u32(a + 4);
                add("mask", type == ACE_MANDATORY_LABEL ? label_policy_str(mask) : hex(mask, 8) + " (" + access_str(mask) + ")",
                    a + 4, 4, type == ACE_MANDATORY_LABEL ? "Integrity policy" : "Access mask");
                add_sid(sid_off, sid);
                const size_t sid_end = sid_off + 8 + 4 * sid.sub_authorities.size();
                if (sid_end < a + ace_size) add("extra_data", bytes_str(a + ace_size - sid_end), sid_end,
                                                a + ace_size - sid_end, "Condition or attribute data (not decoded)");
            } else {
                add("content", bytes_str(ace_size - sizeof(ACEHead)), a + sizeof(ACEHead), ace_size - sizeof(ACEHead),
                    "Object ACE: flags, GUIDs and SID (not decoded)");
            }
            a += ace_size;
        }
    };

    if (!has(base, sizeof(SecurityDescHead))) return;
    SecurityDescHead head{};
    StructReader::from_bytes(head, d, base);
    auto offset_str = [](uint32_t offset) { return offset ? std::to_string(offset) : std::string("0 (none)"); };
    group = "Security descriptor header";
    add("revision", std::to_string(head.revision), base, 1, "Descriptor revision");
    add("padding", hex(head.padding, 2), base + 1, 1, "Unused");
    add("control", control_str(head.control), base + 2, 2, "Control flags");
    add("owner_offset", offset_str(head.owner_offset), base + 4, 4, "Offset of the owner SID");
    add("group_offset", offset_str(head.group_offset), base + 8, 4, "Offset of the group SID");
    add("sacl_offset", offset_str(head.sacl_offset), base + 12, 4, "Offset of the SACL (audit)");
    add("dacl_offset", offset_str(head.dacl_offset), base + 16, 4, "Offset of the DACL (permissions)");

    const size_t limit = d.size() - base;
    for (const auto& [label, offset] : {std::pair<std::string, uint32_t>{"Owner", head.owner_offset},
                                        std::pair<std::string, uint32_t>{"Group", head.group_offset}}) {
        if (offset == 0 || offset >= limit) continue;
        const Sid sid = sid_at(base + offset, d.size());
        group = label + " · " + account_str(account(sid));
        add_sid(base + offset, sid);
    }
    if ((head.control & SD_SACL_PRESENT) && head.sacl_offset && head.sacl_offset < limit) add_acl("SACL", base + head.sacl_offset);
    if ((head.control & SD_DACL_PRESENT) && head.dacl_offset && head.dacl_offset < limit) add_acl("DACL", base + head.dacl_offset);

    // disk order
    std::stable_sort(fields.begin() + static_cast<std::ptrdiff_t>(first), fields.end(),
                     [](const AttributeField& a, const AttributeField& b) { return a.offset < b.offset; });
}

/***** USN journal helpers *****/

constexpr uint32_t USN_FILE_ATTRIBUTE_DIRECTORY = 0x10;

const FlagNames& usn_reason_names() {
    static const FlagNames names = {
        {0x00000001, "Data overwrite"}, {0x00000002, "Data extend"}, {0x00000004, "Data truncation"},
        {0x00000010, "Named data overwrite"}, {0x00000020, "Named data extend"},
        {0x00000040, "Named data truncation"}, {0x00000100, "File create"}, {0x00000200, "File delete"},
        {0x00000400, "EA change"}, {0x00000800, "Security change"}, {0x00001000, "Rename old name"},
        {0x00002000, "Rename new name"}, {0x00004000, "Indexable change"}, {0x00008000, "Basic info change"},
        {0x00010000, "Hard link change"}, {0x00020000, "Compression change"},
        {0x00040000, "Encryption change"}, {0x00080000, "Object ID change"},
        {0x00100000, "Reparse point change"}, {0x00200000, "Stream change"},
        {0x00400000, "Transacted change"}, {0x00800000, "Integrity change"},
        {0x01000000, "Desired storage class change"}, {0x80000000, "Close"},
    };
    return names;
}

std::string usn_source_str(uint32_t source) {
    static const FlagNames names = {
        {0x1, "Data management"}, {0x2, "Auxiliary data"}, {0x4, "Replication management"},
        {0x8, "Client replication management"},
    };
    return source ? flags_str(source, 8, names) : "0x00000000 (made by a user or application)";
}

std::string usn_attributes_str(uint32_t attributes) {
    std::string text = file_flags_str(attributes);
    if (attributes & USN_FILE_ATTRIBUTE_DIRECTORY) {
        text = text.find('(') == std::string::npos ? text + " (Directory)" : text.insert(text.find('(') + 1, "Directory, ");
    }
    return text;
}

UsnRecordSummary usn_summary(const UsnRecord& record, uint64_t lowest_valid_usn) {
    const UsnRecordHead& head = record.head;
    UsnRecordSummary summary;
    summary.offset = record.offset;
    summary.usn = head.usn;
    summary.time = filetime_str(head.timestamp);
    summary.name = record.name;
    summary.file_entry = StructReader::u48(head.file_ref);
    summary.file_sequence = head.file_seq;
    summary.parent_entry = StructReader::u48(head.parent_ref);
    summary.parent_sequence = head.parent_seq;
    summary.reason = head.reason;
    summary.reasons = flag_names(head.reason, usn_reason_names());
    if (summary.reasons.empty()) summary.reasons = hex(head.reason, 8);
    summary.attributes = usn_attributes_str(head.file_attributes);
    summary.is_directory = head.file_attributes & USN_FILE_ATTRIBUTE_DIRECTORY;
    summary.purged = head.usn < lowest_valid_usn;
    summary.usn_mismatch = head.usn != record.offset;
    return summary;
}

std::vector<AttributeField> usn_record_fields(const std::vector<uint8_t>& d, uint64_t shift) {
    std::vector<AttributeField> fields;
    UsnRecordHead head{};
    if (!StructReader::from_bytes(head, d)) return fields;
    auto add = [&](const std::string& name, const std::string& value, size_t offset, size_t size,
                   const std::string& desc, const std::string& group) {
        if (offset + size <= d.size()) {
            fields.push_back({name, value, static_cast<uint32_t>(shift + offset), static_cast<uint32_t>(size), desc, group});
        }
    };
    const std::string header = "USN record header (version " + std::to_string(head.major_version) + "." +
                               std::to_string(head.minor_version) + ")";
    add("record_length", bytes_str(head.length), 0, 4, "Size of the record, name included", header);
    add("major_version", std::to_string(head.major_version), 4, 2, "Major version (2: 64-bit file references)", header);
    add("minor_version", std::to_string(head.minor_version), 6, 2, "Minor version", header);
    add("file_reference", mft_ref_str(StructReader::u64(d.data() + 8)), 8, 8, "MFT entry of the file", header);
    add("parent_reference", mft_ref_str(StructReader::u64(d.data() + 16)), 16, 8, "MFT entry of its directory", header);
    add("usn", group_digits(head.usn), 24, 8, "Update sequence number (offset of the record in $J)", header);
    add("timestamp", filetime_str(head.timestamp), 32, 8, "When the change was recorded", header);
    add("reason", flags_str(head.reason, 8, usn_reason_names()), 40, 4, "What changed", header);
    add("source_info", usn_source_str(head.source_info), 44, 4, "Who made the change", header);
    add("security_id", std::to_string(head.security_id), 48, 4, "Security ID (index into $Secure)", header);
    add("file_attributes", usn_attributes_str(head.file_attributes), 52, 4, "File attributes", header);
    add("name_length", bytes_str(head.name_length), 56, 2, "Length of the name", header);
    add("name_offset", std::to_string(head.name_offset), 58, 2, "Offset of the name", header);

    const size_t name_end = static_cast<size_t>(head.name_offset) + head.name_length;
    if (head.name_offset >= sizeof(UsnRecordHead) && name_end <= d.size() && name_end <= head.length) {
        add("name", utils::utf16le_to_utf8(d.data() + head.name_offset, head.name_length), head.name_offset,
            head.name_length, "File name (UTF-16)", "Name");
        if (name_end < head.length) add("padding", bytes_str(head.length - name_end), name_end, head.length - name_end,
                                        "Up to a multiple of 8 bytes", "Name");
    }
    return fields;
}

std::optional<AttributeSummary> stream_summary(FileSystemContext& context, uint64_t entry_number, const std::string& name) {
    MFTEntry entry = read_mft_entry(context, entry_number);
    if (!entry.valid) return std::nullopt;
    for (const LocatedAttr& located : collect_all_attributes(context, entry)) {
        if (located.attr.header.type == ATTR_DATA && located.attr.name == name) return make_attribute_summary(context, located);
    }
    return std::nullopt;
}

} // namespace

/***** Opening *****/

std::unique_ptr<NtfsHandler> NtfsHandler::open(const std::string& path, bool is_partition, std::string* error) {

    std::string open_error;
    auto context = create_context(path, is_partition, &open_error);
    if (!context) {
        utils::set_error(error, open_error);
        return nullptr;
    }
    if (identify_filesystem(*context) != FSType::FS_NTFS) {
        utils::set_error(error, "'" + path + "' is not an NTFS file system: its boot sector does not have the "
                  "\"NTFS    \" signature.");
        return nullptr;
    }
    return create(std::move(context), path, is_partition, error);
}

std::unique_ptr<NtfsHandler> NtfsHandler::create(std::unique_ptr<FileSystemContext> context,
                                                 const std::string& path, bool is_partition,
                                                 std::string* error) {
    if (!context || context->type != FSType::FS_NTFS) {
        utils::set_error(error, "'" + path + "' is not an NTFS file system.");
        return nullptr;
    }
    std::string init_error;
    if (!initialize(*context, &init_error)) {
        utils::set_error(error, "NTFS metadata could not be initialized: " + init_error);
        return nullptr;
    }

    std::unique_ptr<NtfsHandler> handler(new NtfsHandler(path, is_partition));
    handler->context_ = std::move(context);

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
    return make_cluster_chunk(analyze_clusters(*context_, page));
}

std::vector<uint8_t> NtfsHandler::raw_cluster_bytes(uint64_t cluster_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    return read_raw_cluster(*context_, cluster_number);
}

uint64_t NtfsHandler::cluster_byte_offset(uint64_t cluster_number) const {
    // NTFS numbers clusters from the start of the volume (cluster 0 = boot sector).
    // data_area_ does not change after create(): no lock needed
    return cluster_number * data_area_.cluster_size_bytes;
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
    summary.base_entry = mft_ref_entry(entry.header.base_reference);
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
        const uint64_t base_number = mft_ref_entry(entry.header.base_reference);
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
        if (has(offset, size)) fields.push_back({name, value, offset, size, desc, ""});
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
            add("name", utils::utf16le_to_utf8(d.data() + 66, name_bytes), 66, name_bytes, "File name (UTF-16LE)");
        }
        break;
    }

    case ATTR_VOLUME_NAME:
        if (n > 0) add("volume_name", utils::utf16le_to_utf8(d.data(), n), 0, static_cast<uint32_t>(n), "Volume label (UTF-16LE)");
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

    case ATTR_SECURITY_DESC:
        add_descriptor_fields(fields, d, 0, 0);
        break;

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
                                                       ATTR_VOLUME_INFO, ATTR_OBJECTID, ATTR_INDEX_ROOT,
                                                       ATTR_SECURITY_DESC};
    if (std::find(parsed_types.begin(), parsed_types.end(), attr.type_code) == parsed_types.end()) return detail;

    // All these attributes are small (a descriptor is under 64 KiB): read them whole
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

/***** Security *****/

std::optional<SecurityDetail> NtfsHandler::security_detail(uint64_t entry_number) {
    std::lock_guard<std::mutex> lock(mutex_);
    MFTEntry entry = read_mft_entry(*context_, entry_number);
    if (!entry.valid) return std::nullopt;

    const auto descriptor = get_security_descriptor(*context_, entry);
    if (!descriptor) return std::nullopt;
    SecurityDetail detail = describe_security(*descriptor, entry.header.flags & MFT_DIR);

    if (const MFTAttr* attr = find_attribute(entry, ATTR_STDINF)) {
        StandardInfoAttr stdinf{};
        StructReader::from_bytes_flexible(stdinf, read_data_attribute(*context_, entry, *attr).resident_data);
        detail.security_id = stdinf.security_id;
    }
    const auto& index = std::get<NTFSImage>(context_->metadata).security_tree;
    const auto it = index.find(detail.security_id);
    if (detail.security_id != 0 && it != index.end()) {
        detail.source = "$Secure:$SDS, byte " + group_digits(it->second.offset) + " (" + bytes_str(it->second.size) + ")";
    } else {
        detail.source = "$SECURITY_DESCRIPTOR attribute of the file";
    }
    return detail;
}

std::optional<AttributeDetail> NtfsHandler::sds_entry_detail(uint32_t security_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& meta = std::get<NTFSImage>(context_->metadata);
    const auto it = meta.security_tree.find(security_id);
    if (it == meta.security_tree.end()) return std::nullopt;
    const SDSEntryHead& location = it->second;

    const auto sds = stream_summary(*context_, MDF_SECURE, "$SDS");
    if (!sds) return std::nullopt;
    AttributeDetail detail;
    detail.summary = *sds;
    detail.total_size = meta.security_descriptors.logical_size;

    // Offsets are those of the whole $SDS stream, like the hex view
    const std::vector<uint8_t> bytes = read_data_portion(*context_, meta.security_descriptors, location.offset, location.size);
    const auto offset = static_cast<uint32_t>(location.offset);
    const std::string header = "$SDS entry header";
    SDSEntryHead head{};
    if (StructReader::from_bytes(head, bytes)) {
        detail.fields.push_back({"hash", hex(head.hash, 8), offset, 4, "Hash of the descriptor", header});
        detail.fields.push_back({"security_id", std::to_string(head.sec_id), offset + 4, 4, "Security ID", header});
        detail.fields.push_back({"offset", group_digits(head.offset), offset + 8, 8, "Offset of this entry in $SDS", header});
        detail.fields.push_back({"size", bytes_str(head.size), offset + 16, 4, "Size of this entry, header included", header});
    }
    add_descriptor_fields(detail.fields, bytes, sizeof(SDSEntryHead), location.offset);

    // Every entry is written twice: the copy is 256 KiB later
    constexpr uint64_t SDS_MIRROR_DISTANCE = 0x40000;
    const std::vector<uint8_t> mirror = read_data_portion(*context_, meta.security_descriptors,
                                                          location.offset + SDS_MIRROR_DISTANCE, location.size);
    if (!bytes.empty() && mirror.size() == bytes.size()) {
        size_t differ = 0;
        for (size_t i = 0; i < bytes.size(); i++) differ += bytes[i] != mirror[i];
        detail.fields.push_back({"mirror", differ ? "Differs in " + bytes_str(differ) : "Identical",
                                 static_cast<uint32_t>(location.offset + SDS_MIRROR_DISTANCE),
                                 static_cast<uint32_t>(bytes.size()), "Copy of this entry", "Mirror copy"});
    }
    detail.structured = !detail.fields.empty();
    return detail;
}

/***** USN journal *****/

UsnJournalInfo NtfsHandler::usn_journal_info() {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& meta = std::get<NTFSImage>(context_->metadata);
    UsnJournalInfo info;
    info.present = meta.usn_journal_entry != 0;
    if (!info.present) return info;
    info.entry_number = meta.usn_journal_entry;

    const DataAttr& journal = meta.j_usnjrnl;
    const UsnMax& max = meta.usn_max;
    // Records never cross a page, so a page start is always the start of a record
    const uint64_t first = next_allocated_offset(journal, 0, meta.cluster_size);
    info.data_start = first - first % USN_PAGE_SIZE;
    info.data_end = journal.logical_size;
    if (info.data_end > info.data_start) {
        info.page_count = (info.data_end - info.data_start + USN_JOURNAL_PAGE_SIZE - 1) / USN_JOURNAL_PAGE_SIZE;
    }

    info.details = {
        {"MFT Entry", std::to_string(info.entry_number)},
        {"Journal ID", hex(max.usn_journal_id, 16)},
        {"Maximum Size", bytes_str(max.max_size)},
        {"Allocation Delta", bytes_str(max.alloc_delta)},
        {"Lowest Valid USN", group_digits(max.lowest_valid_usn)},
        {"$J Size", bytes_str(journal.logical_size)},
        {"Purged (sparse)", bytes_str(info.data_start)},
        {"Records Area", bytes_str(info.data_end - std::min(info.data_end, info.data_start))},
    };
    if (meta.volume_info.flags & VOL_DELETE_USN) {
        info.warnings.push_back("The volume says the journal was being deleted (DELETE_USN): its records may be incomplete.");
    }
    if (journal.logical_size == 0) info.warnings.push_back("The journal has no records ($J is empty or missing).");
    return info;
}

UsnJournalPage NtfsHandler::usn_journal_page(uint64_t page) {
    const UsnJournalInfo info = usn_journal_info();
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& meta = std::get<NTFSImage>(context_->metadata);
    UsnJournalPage result;
    result.page = page;
    result.page_count = info.page_count;
    if (page >= info.page_count) return result;

    result.start = info.data_start + page * USN_JOURNAL_PAGE_SIZE;
    result.end = std::min(info.data_end, result.start + USN_JOURNAL_PAGE_SIZE);
    for (const UsnRecord& record : get_usnjrnl_entries(*context_, result.start, result.end - result.start)) {
        result.records.push_back(usn_summary(record, meta.usn_max.lowest_valid_usn));
    }
    return result;
}

std::optional<AttributeDetail> NtfsHandler::usn_record_detail(uint64_t offset) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& meta = std::get<NTFSImage>(context_->metadata);
    if (meta.usn_journal_entry == 0) return std::nullopt;
    const auto stream = stream_summary(*context_, meta.usn_journal_entry, "$J");
    if (!stream) return std::nullopt;

    std::vector<uint8_t> bytes = read_data_portion(*context_, meta.j_usnjrnl, offset, USN_MAX_RECORD);
    UsnRecordHead head{};
    if (!StructReader::from_bytes(head, bytes) || head.length < sizeof(UsnRecordHead)) return std::nullopt;
    bytes.resize(std::min<size_t>(bytes.size(), head.length));

    AttributeDetail detail;
    detail.summary = *stream;
    detail.total_size = meta.j_usnjrnl.logical_size;
    detail.fields = usn_record_fields(bytes, offset);
    detail.structured = !detail.fields.empty();
    return detail;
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
                entry_node->display_text = file_name + "  (Ref: " + std::to_string(mft_ref_entry(ref)) + ")";
                entry_node->details.push_back({"Name", file_name});
                entry_node->details.push_back({"File Reference", mft_ref_str(ref)});
                entry_node->file_reference = static_cast<int64_t>(mft_ref_entry(ref));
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
                SDSEntryHead location{};
                if ((root.name == "$SII" || root.name == "$SDH") && StructReader::from_bytes(location, e.data)) {
                    entry_node->details.push_back({"Hash", hex(location.hash, 8)});
                    entry_node->details.push_back({"Security ID", std::to_string(location.sec_id)});
                    entry_node->details.push_back({"Offset in $SDS", group_digits(location.offset)});
                    entry_node->details.push_back({"Descriptor Size", bytes_str(location.size)});
                    entry_node->security_id = location.sec_id;
                }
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
