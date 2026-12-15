// Command line inspector for the NTFS parser. Useful to check the parser
// against The Sleuth Kit (fsstat / istat / icat / fls) on the same image.

#include <cstring>
#include <functional>
#include <iostream>
#include <string>

#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/ntfs/attr_proc.h"
#include "fs_analyzer/ntfs/boot_proc.h"
#include "fs_analyzer/ntfs/cluster_proc.h"
#include "fs_analyzer/ntfs/entry_proc.h"
#include "fs_analyzer/ntfs/idx_proc.h"
#include "fs_analyzer/utils/hex_printer.h"
#include "fs_analyzer/utils/struct_reader.h"
#include "logic/ntfs_handler.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using namespace ntfs;

namespace {

std::unique_ptr<FileSystemContext> open_image(const std::string& path) {
    std::string open_error;
    auto context = create_context(path, false, &open_error);
    if (!context) {
        std::cerr << "Error: " << open_error << std::endl;
        return nullptr;
    }
    if (identify_filesystem(*context) != FSType::FS_NTFS) {
        std::cerr << "Error: not an NTFS file system" << std::endl;
        return nullptr;
    }
    std::string error;
    if (!initialize(*context, &error)) {
        std::cerr << "Error: " << error << std::endl;
        return nullptr;
    }
    return context;
}

void cmd_info(FileSystemContext& ctx) {
    const auto& meta = std::get<NTFSImage>(ctx.metadata);
    const ClusterTotals totals = count_clusters(ctx);
    std::cout << "Volume name:        " << meta.volume_name << "\n"
              << "NTFS version:       " << int(meta.volume_info.max_version) << "." << int(meta.volume_info.min_version) << "\n"
              << "Cluster size:       " << meta.cluster_size << "\n"
              << "Total clusters:     " << meta.total_clusters << "\n"
              << "MFT start cluster:  " << meta.boot_sector_info.cluster_MFT_start << "\n"
              << "MFT entry size:     " << meta.entry_size << "\n"
              << "Index record size:  " << meta.index_record_size << "\n"
              << "MFT entries:        " << mft_entry_count(ctx) << "\n"
              << "MFT runs:           " << meta.mft_data.runs.size() << "\n"
              << "Used clusters:      " << totals.used << "\n"
              << "Free clusters:      " << totals.free << "\n"
              << "Bad clusters:       " << totals.bad << "\n";
    for (const auto& [type, def] : meta.attribute_definitions) {
        std::cout << "AttrDef " << type << " " << def.name << " flags=0x" << std::hex << def.flags << std::dec << "\n";
    }
}

void cmd_list(FileSystemContext& ctx, uint64_t start, int count) {
    auto [entries, checked] = read_entries(ctx, start, count);
    for (MFTEntry& entry : entries) {
        std::cout << entry.number << "\t" << get_file_name(ctx, entry) << "\n";
    }
    std::cerr << "slots checked: " << checked << std::endl;
}

void cmd_entry(FileSystemContext& ctx, uint64_t number) {
    MFTEntry entry = read_mft_entry(ctx, number);
    if (!entry.valid) {
        std::cout << "Invalid entry\n";
        return;
    }
    std::cout << "Entry " << number << " seq=" << entry.header.sequence_value << " flags=" << entry.header.flags
              << " used=" << entry.header.used_size << " alloc=" << entry.header.alloc_size
              << " fixup_ok=" << entry.fixup_ok << " base=" << mft_ref_entry(entry.header.base_reference)
              << " next_attr_id=" << entry.header.next_attr_id << " free=" << entry.free_space << "\n";
    std::cout << "Name: " << get_file_name(ctx, entry) << "\n";
    for (const LocatedAttr& located : collect_all_attributes(ctx, entry)) {
        const MFTAttr& attr = located.attr;
        DataAttr data = read_data_attribute(ctx, *located.entry, attr);
        std::cout << "  [" << located.entry_number << "] " << get_attr_name(ctx, attr.header.type)
                  << " (" << attr.header.type << "-" << attr.header.attr_id << ")"
                  << " name='" << attr.name << "' "
                  << (attr.header.resident_flag ? "non-resident" : "resident")
                  << " size=" << data.logical_size;
        if (!data.is_resident) {
            std::cout << " vcn=" << attr.content.non_resident_attr.VCN_start << "-" << attr.content.non_resident_attr.VCN_end
                      << " runs:";
            for (const DataRun& run : data.runs) {
                std::cout << " " << (run.is_sparse ? std::string("sparse") : std::to_string(run.cluster_offset))
                          << "+" << run.cluster_count;
            }
        }
        std::cout << "\n";
    }
}

void cmd_cat(FileSystemContext& ctx, uint64_t number, uint32_t type, const std::string& name) {
#ifdef _WIN32
    // Binary output: in text mode Windows turns every 0x0A byte into 0x0D 0x0A
    std::cout.flush();
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    MFTEntry entry = read_mft_entry(ctx, number);
    bool found = false;
    DataAttr data = read_full_data_attribute(ctx, entry, type, name, &found);
    if (!found) {
        std::cerr << "Attribute not found" << std::endl;
        return;
    }
    const uint64_t block = 1 << 20;
    for (uint64_t off = 0; off < data.logical_size; off += block) {
        auto bytes = read_data_portion(ctx, data, off, block);
        std::cout.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
}

void cmd_index(FileSystemContext& ctx, uint64_t number, const std::string& name) {
    IdxRoot root = get_index(ctx, number, name);
    if (!root.found) {
        std::cout << "Index not found\n";
        return;
    }
    const bool is_dir = root.head.type == ATTR_FILENAME;
    size_t nodes = 0, max_depth = 0;
    std::function<void(const IdxNode&, size_t)> walk = [&](const IdxNode& node, size_t depth) {
        nodes++;
        max_depth = std::max(max_depth, depth);
        if (!node.error.empty()) std::cerr << "node error: " << node.error << std::endl;
        for (const IdxEntry& e : node.entries) {
            if (e.child) walk(*e.child, depth + 1);
            if (e.head.flags & IDX_LAST) continue;
            if (is_dir) {
                std::cout << StructReader::u48(e.head.file_ref) << "\t" << get_file_name_from_idxentry(e.content) << "\n";
            } else {
                std::cout << "key " << e.content.size() << "B data " << e.data.size() << "B\n";
            }
        }
    };
    walk(root.node, 1);
    std::cerr << "nodes=" << nodes << " depth=" << max_depth << " record_size=" << root.record_size << std::endl;
}

void cmd_clusters(FileSystemContext& ctx, uint64_t chunk) {
    ClusterStatus status = analyze_clusters(ctx, chunk);
    uint64_t counts[3] = {0, 0, 0};
    for (auto s : status.clusters) counts[s]++;
    std::cout << "chunk " << chunk << " start=" << status.start_cluster << " n=" << status.clusters.size()
              << " free=" << counts[0] << " used=" << counts[1] << " bad=" << counts[2] << "\n";
}

// Bad cluster runs as "<first cluster>\t<count>", read page by page through
// analyze_clusters (what the Data Area tab paints), not from $BadClus directly
void cmd_bad(FileSystemContext& ctx) {
    uint64_t run_start = 0, run_length = 0;
    auto flush = [&]() {
        if (run_length) std::cout << run_start << "\t" << run_length << "\n";
        run_length = 0;
    };
    const uint64_t chunks = cluster_chunk_count(ctx);
    for (uint64_t chunk = 0; chunk < chunks; chunk++) {
        ClusterStatus status = analyze_clusters(ctx, chunk);
        for (size_t i = 0; i < status.clusters.size(); i++) {
            const uint64_t cluster = status.start_cluster + i;
            if (status.clusters[i] != ClusterStatus::BAD) continue;
            if (run_length && cluster == run_start + run_length) {
                run_length++;
            } else {
                flush();
                run_start = cluster;
                run_length = 1;
            }
        }
    }
    flush();
}

// Goes through every allocated entry with the same calls the GUI makes (summary,
// layout, parsed attributes, attribute bytes, index trees) and every cluster page.
// It does not compare anything: it exists to catch crashes and parser errors,
// ideally in a sanitizer build, on valid and on corrupted images.
int cmd_walk(const std::string& path) {
    std::string error;
    auto handler = logic::NtfsHandler::open(path, false, &error);
    if (!handler) {
        std::cerr << "Error: " << error << std::endl;
        return 2;
    }
    handler->boot_sector_info();
    const logic::DataAreaInfo area = handler->data_area_info();
    for (uint64_t page = 0; page < area.total_pages; page++) handler->cluster_chunk(page);
    if (area.total_clusters > 0) {
        handler->raw_cluster_bytes(0);
        handler->raw_cluster_bytes(area.total_clusters - 1);
    }

    std::function<size_t(const logic::IndexTreeDisplayNode&)> count_nodes = [&](const logic::IndexTreeDisplayNode& n) {
        size_t total = 1;
        for (const auto& child : n.children) total += count_nodes(*child);
        return total;
    };

    size_t entries = 0, attributes = 0, indexes = 0, index_nodes = 0, bytes = 0;
    const uint64_t total = handler->mft_entry_count();
    for (uint64_t next = 0; next < total;) {
        auto [page, checked] = handler->mft_entries_paginated(next, 64);
        if (checked == 0) break;
        next += checked;
        for (const logic::MFTEntrySummary& summary : page) {
            entries++;
            handler->mft_entry_layout(summary.entry_number);
            for (const logic::AttributeSummary& attr : summary.attributes) {
                attributes++;
                handler->parsed_attribute_detail(summary.entry_number, attr);
                // First and last page of the content, as the hex view would show them
                bytes += handler->raw_attribute_bytes(summary.entry_number, attr.type_code, attr.attr_id, 0, 512).size();
                if (attr.data_size > 512) {
                    bytes += handler->raw_attribute_bytes(summary.entry_number, attr.type_code, attr.attr_id,
                                                          attr.data_size - 512, 512).size();
                }
                if (attr.type_code == ATTR_INDEX_ROOT) {
                    if (auto tree = handler->index_tree(summary.entry_number, attr.custom_name)) {
                        indexes++;
                        index_nodes += count_nodes(*tree);
                    }
                }
            }
        }
    }
    std::cout << "walk: entries=" << entries << " attributes=" << attributes << " indexes=" << indexes
              << " index_nodes=" << index_nodes << " bytes_read=" << bytes << " cluster_pages=" << area.total_pages << "\n";
    return 0;
}

int usage(const char* prog) {
    std::cerr << "Usage:\n"
              << "  " << prog << " <image> info\n"
              << "  " << prog << " <image> list <start> <count>\n"
              << "  " << prog << " <image> entry <n>\n"
              << "  " << prog << " <image> cat <n> <type> [name]\n"
              << "  " << prog << " <image> index <n> [name]\n"
              << "  " << prog << " <image> clusters <chunk>\n"
              << "  " << prog << " <image> bad\n"
              << "  " << prog << " <image> raw <n>\n"
              << "  " << prog << " <image> walk\n";
    return 1;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string(argv[1]) == "--version") {
        std::cout << "ntfs_inspect " << NTFS_VISUALIZER_VERSION << "\n";
        return 0;
    }
    if (argc < 3) return usage(argv[0]);
    if (std::string(argv[2]) == "walk") return cmd_walk(argv[1]);
    auto ctx = open_image(argv[1]);
    if (!ctx) return 2;

    const std::string cmd = argv[2];
    auto arg = [&](int i) -> uint64_t { return i < argc ? std::stoull(argv[i], nullptr, 0) : 0; };
    auto sarg = [&](int i) -> std::string { return i < argc ? argv[i] : ""; };

    if (cmd == "info") cmd_info(*ctx);
    else if (cmd == "list") cmd_list(*ctx, arg(3), static_cast<int>(arg(4)));
    else if (cmd == "entry") cmd_entry(*ctx, arg(3));
    else if (cmd == "cat") cmd_cat(*ctx, arg(3), static_cast<uint32_t>(arg(4)), sarg(5));
    else if (cmd == "index") cmd_index(*ctx, arg(3), sarg(4));
    else if (cmd == "clusters") cmd_clusters(*ctx, arg(3));
    else if (cmd == "bad") cmd_bad(*ctx);
    else if (cmd == "raw") HexPrinter::print(read_mft_entry(*ctx, arg(3)).raw);
    else return usage(argv[0]);
    return 0;
}
