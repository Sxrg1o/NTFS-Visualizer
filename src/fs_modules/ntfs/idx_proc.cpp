#include "fs_analyzer/ntfs/idx_proc.h"

#include <algorithm>
#include <functional>
#include <set>

#include "fs_analyzer/ntfs/attr_proc.h"
#include "fs_analyzer/ntfs/entry_proc.h"
#include "fs_analyzer/utils/encoding.h"
#include "fs_analyzer/utils/struct_reader.h"

namespace ntfs {

/* Processing Indexes */

namespace {

constexpr int kMaxTreeDepth = 32;   // Protection against corrupt (cyclic) trees

} // namespace

// Parses a node: an IdxNodeHead followed by index entries. All offsets of the
// header are relative to the header itself.
IdxNode parse_index_node(const std::vector<uint8_t>& buffer, size_t node_offset, bool is_directory) {
    IdxNode node;
    if (!StructReader::from_bytes(node.head, buffer, node_offset)) {
        node.error = "Index node header out of bounds";
        return node;
    }

    size_t offset = node_offset + node.head.start_off;
    size_t end = node_offset + std::min(node.head.end_used_off, node.head.end_alloc_off);
    end = std::min(end, buffer.size());

    while (offset + sizeof(IdxEntryHead) <= end) {
        IdxEntry entry;
        StructReader::from_bytes(entry.head, buffer, offset);
        const size_t length = entry.head.length_entry;
        if (length < sizeof(IdxEntryHead) || offset + length > end) {
            node.error = "Malformed index entry at offset " + std::to_string(offset);
            break;
        }

        const bool has_child = entry.head.flags & IDX_SUBNODE;
        const size_t entry_end = offset + length;
        const size_t key_limit = has_child && length >= sizeof(IdxEntryHead) + 8 ? entry_end - 8 : entry_end;

        // Key (for directories: a copy of the $FILE_NAME attribute)
        const size_t key_start = offset + sizeof(IdxEntryHead);
        const size_t key_end = std::min(key_start + entry.head.length_stream, key_limit);
        if (key_end > key_start) entry.content.assign(buffer.begin() + key_start, buffer.begin() + key_end);

        // View indexes ($SDH, $SII, $O, $Q, $R) also carry a data part
        if (!is_directory && !(entry.head.flags & IDX_LAST)) {
            const uint16_t data_offset = StructReader::u16(buffer.data() + offset);
            const uint16_t data_length = StructReader::u16(buffer.data() + offset + 2);
            const size_t data_start = offset + data_offset;
            if (data_length > 0 && data_start + data_length <= key_limit) {
                entry.data.assign(buffer.begin() + data_start, buffer.begin() + data_start + data_length);
            }
        }

        // The child VCN is always the last 8 bytes of the entry (after padding)
        if (has_child && length >= sizeof(IdxEntryHead) + 8) {
            entry.child_vcn = StructReader::u64(buffer.data() + entry_end - 8);
        }

        node.entries.push_back(std::move(entry));
        if (node.entries.back().head.flags & IDX_LAST) break;
        offset = entry_end;
    }
    return node;
}

// Process an index record given its VCN
IdxRecord get_index_record(FileSystemContext& context, const DataAttr& index_alloc, uint64_t vcn,
                           uint32_t record_size, bool is_directory) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    IdxRecord record;
    record.node.vcn = vcn;

    // VCNs count clusters, unless index records are smaller than a cluster:
    // then they count 512-byte blocks
    const uint64_t vcn_unit = record_size >= image_meta.cluster_size ? image_meta.cluster_size : NTFS_FIXUP_BLOCK;
    const uint64_t offset = vcn * vcn_unit;
    record.node.record_offset = offset;

    std::vector<uint8_t> data = read_data_portion(context, index_alloc, offset, record_size);
    if (data.size() < record_size || !StructReader::from_bytes(record.head, data)) {
        record.node.error = "INDX record at VCN " + std::to_string(vcn) + " is outside of $INDEX_ALLOCATION";
        return record;
    }
    if (record.head.signature != NTFS_IDXREC_MAGIC) {
        record.node.error = "Missing INDX signature at VCN " + std::to_string(vcn);
        return record;
    }
    if (!apply_fixup(data, record.head.fixup_off, record.head.fixup_entries)) {
        record.node.error = "Fixup mismatch in INDX record at VCN " + std::to_string(vcn);
        // Keep parsing: the data is still useful for an educational view
    }

    std::string fixup_error = record.node.error;
    record.node = parse_index_node(data, sizeof(IdxRecordHead), is_directory);
    record.node.vcn = vcn;
    record.node.record_offset = offset;
    if (record.node.error.empty()) record.node.error = fixup_error;
    return record;
}

// Process a generic index given its entry number and its name ($I30, $SDH, $SII, $O, $Q, $R...)
IdxRoot get_index(FileSystemContext& context, uint64_t entry_number, const std::string& name) {
    const auto& image_meta = std::get<NTFSImage>(context.metadata);
    IdxRoot root;
    MFTEntry entry = read_mft_entry(context, entry_number);
    if (!entry.valid) return root;

    // $INDEX_ROOT may live in an extension entry when the file has an $ATTRIBUTE_LIST
    std::vector<LocatedAttr> attrs = collect_all_attributes(context, entry);
    const LocatedAttr* root_attr = nullptr;
    for (const LocatedAttr& located : attrs) {
        if (located.attr.header.type == ATTR_INDEX_ROOT && (name.empty() || located.attr.name == name)) {
            root_attr = &located;
            break;
        }
    }
    if (!root_attr || root_attr->attr.header.resident_flag != ATTR_RESIDENT) return root;

    DataAttr root_data = read_data_attribute(context, *root_attr->entry, root_attr->attr);
    if (!StructReader::from_bytes(root.head, root_data.resident_data)) return root;

    root.found = true;
    root.name = root_attr->attr.name;
    root.record_size = root.head.size_bytes ? root.head.size_bytes : image_meta.index_record_size;
    const bool is_directory = root.head.type == ATTR_FILENAME;

    root.node = parse_index_node(root_data.resident_data, sizeof(IdxRootHead), is_directory);
    root.node.is_root = true;

    bool has_alloc = false;
    DataAttr alloc = read_full_data_attribute(context, entry, ATTR_INDEX_ALLOCATION, root.name, &has_alloc);
    if (!has_alloc) return root;

    // Walk the whole B-tree (every level), protecting against cycles
    std::set<uint64_t> visited;
    std::function<void(IdxNode&, int)> load_children = [&](IdxNode& node, int depth) {
        for (IdxEntry& idx_entry : node.entries) {
            if (!(idx_entry.head.flags & IDX_SUBNODE)) continue;
            if (depth >= kMaxTreeDepth || !visited.insert(idx_entry.child_vcn).second) continue;

            IdxRecord record = get_index_record(context, alloc, idx_entry.child_vcn, root.record_size, is_directory);
            auto child = std::make_shared<IdxNode>(std::move(record.node));
            load_children(*child, depth + 1);
            idx_entry.child = child;
        }
    };
    load_children(root.node, 0);

    return root;
}

static std::optional<uint64_t> find_in_node(const IdxNode& node, const std::string& name) {
    for (const IdxEntry& entry : node.entries) {
        const bool has_key = !(entry.head.flags & IDX_LAST);
        if (has_key && get_file_name_from_idxentry(entry.content) == name) {
            return StructReader::u48(entry.head.file_ref);
        }
        if (entry.child) {
            if (auto found = find_in_node(*entry.child, name)) return found;
        }
    }
    return std::nullopt;
}

std::optional<uint64_t> find_in_index(const IdxRoot& root, const std::string& name) {
    if (!root.found) return std::nullopt;
    return find_in_node(root.node, name);
}

std::string get_file_name_from_idxentry(const std::vector<uint8_t>& content) {
    FileNameAttr file_name_struct;
    if (!StructReader::from_bytes(file_name_struct, content)) {
        return "";
    }

    const size_t name_length_bytes = static_cast<size_t>(file_name_struct.name_length) * sizeof(uint16_t);
    if (content.size() < sizeof(FileNameAttr) + name_length_bytes) {
        return "[Error: name longer than the key]";
    }
    return utils::utf16le_to_utf8(content.data() + sizeof(FileNameAttr), name_length_bytes);
}

} // namespace ntfs
