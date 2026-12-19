// Command line inspector for the FAT parser. Useful to check it against The
// Sleuth Kit (fsstat / fls / icat) on the same image.

#include <algorithm>
#include <exception>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "logic/fat_handler.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using logic::DirEntryLayout;
using logic::DirEntrySummary;
using logic::FATHandler;

namespace {

// Calls `visit(dir_cluster, entry, path)` for every entry below a directory.
// Deleted directories are not entered: their chain is lost.
using Visitor = std::function<void(uint32_t, const DirEntrySummary&, const std::string&)>;

void walk_directory(FATHandler& fat, uint32_t dir_cluster, const std::string& path, const Visitor& visit) {
    std::set<uint32_t> visited;
    std::function<void(uint32_t, const std::string&)> walk = [&](uint32_t cluster, const std::string& prefix) {
        if (!visited.insert(cluster).second) return;
        for (const DirEntrySummary& entry : fat.list_directory(cluster)) {
            if (entry.name == "." || entry.name == "..") continue;
            visit(cluster, entry, prefix + entry.name);
            if (entry.is_directory && !entry.is_deleted && entry.first_cluster != 0) {
                walk(entry.first_cluster, prefix + entry.name + "/");
            }
        }
    };
    walk(dir_cluster, path);
}

// Detail of the entry at path. A live entry goes before a deleted one with the same name.
std::optional<DirEntryLayout> find_entry(FATHandler& fat, const std::string& path) {
    uint32_t dir_cluster = 0;
    std::optional<DirEntryLayout> found;
    for (size_t start = 0; start < path.size();) {
        const size_t end = std::min(path.find('/', start), path.size());
        const std::string name = path.substr(start, end - start);
        start = end + 1;
        if (name.empty()) continue;

        if (found) {
            if (!found->summary.is_directory || found->summary.is_deleted) return std::nullopt;
            dir_cluster = found->summary.first_cluster;
        }
        const std::vector<DirEntrySummary> entries = fat.list_directory(dir_cluster);
        const DirEntrySummary* match = nullptr;
        for (const DirEntrySummary& entry : entries) {
            if (entry.name != name || entry.is_volume_label) continue;
            if (!match || (match->is_deleted && !entry.is_deleted)) match = &entry;
        }
        if (!match) return std::nullopt;
        found = fat.get_dir_entry_layout(dir_cluster, match->index);
    }
    return found;
}

int not_found(const std::string& path) {
    std::cerr << "Error: '" << path << "' not found" << std::endl;
    return 3;
}

void print_chain(const logic::FATChainInfo& chain) {
    std::cout << "Chain:    " << (chain.summary.empty() ? "-" : chain.summary) << "\n"
              << "Clusters: " << chain.n_clusters << " in " << chain.runs.size() << " runs\n"
              << "End:      " << chain.end << "\n";
}

int cmd_info(FATHandler& fat) {
    for (const logic::BootSectorField& field : fat.boot_sector_info().fields) {
        std::cout << field.description << ": " << field.value << "\n";
    }
    const logic::DataAreaInfo area = fat.data_area_info();
    std::cout << "FAT entry size: " << fat.entry_bits() << " bits\n"
              << "FAT copies: " << fat.fat_copies().summary << "\n"
              << "Cluster size: " << area.cluster_size_bytes << "\n"
              << "Total clusters: " << area.total_clusters << "\n"
              << "Used clusters: " << area.used_clusters << "\n"
              << "Free clusters: " << area.free_clusters << "\n"
              << "Bad clusters: " << area.bad_clusters << "\n";
    return 0;
}

// "<cluster>\t<value in the active FAT>\t<value in the other one>"
int cmd_diff(FATHandler& fat) {
    const logic::FATCopiesInfo& copies = fat.fat_copies();
    for (uint32_t cluster : copies.diff_clusters) {
        const std::vector<logic::FATEntrySummary> entry = fat.list_fat_entries(cluster, 1);
        if (entry.empty() || !entry.front().other) continue;
        std::cout << cluster << std::hex << std::showbase << "\t" << entry.front().raw << "\t" << entry.front().other->raw
                  << std::dec << std::noshowbase << "\n";
    }
    std::cerr << copies.summary << std::endl;
    return 0;
}

int cmd_list(FATHandler& fat, const std::string& path) {
    uint32_t dir_cluster = 0;
    std::string prefix;
    if (path.find_first_not_of('/') != std::string::npos) {
        const auto dir = find_entry(fat, path);
        if (!dir) return not_found(path);
        if (!dir->summary.is_directory || dir->summary.is_deleted) {
            std::cerr << "Error: '" << path << "' is not a directory that can be read" << std::endl;
            return 3;
        }
        dir_cluster = dir->summary.first_cluster;
        prefix = path.back() == '/' ? path : path + "/";
    }
    walk_directory(fat, dir_cluster, prefix, [](uint32_t, const DirEntrySummary& entry, const std::string& name) {
        std::cout << (entry.is_volume_label ? "v" : entry.is_directory ? "d" : "r") << (entry.is_deleted ? "*" : "")
                  << "\t" << entry.first_cluster << "\t" << entry.size << "\t" << entry.modified << "\t" << name << "\n";
    });
    return 0;
}

int cmd_entry(FATHandler& fat, const std::string& path) {
    const auto entry = find_entry(fat, path);
    if (!entry) return not_found(path);
    std::cout << "Name:     " << entry->summary.name << (entry->summary.is_deleted ? " (deleted)" : "") << "\n";
    print_chain(entry->chain);
    for (const logic::BootSectorField& field : entry->all.fields) {
        std::cout << "  " << field.offset << "+" << field.size << "\t" << field.description << ": " << field.value << "\n";
    }
    return 0;
}

int cmd_cat(FATHandler& fat, const std::string& path) {
    const auto entry = find_entry(fat, path);
    if (!entry) return not_found(path);
    if (entry->summary.is_directory || entry->summary.is_deleted) {
        std::cerr << "Error: '" << path << "' is " << (entry->summary.is_deleted ? "deleted: its chain is lost" : "a directory") << std::endl;
        return 3;
    }
#ifdef _WIN32
    // Binary output: in text mode Windows turns every 0x0A byte into 0x0D 0x0A
    std::cout.flush();
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    uint64_t left = entry->summary.size;
    for (const logic::ClusterRun& run : entry->chain.runs) {
        for (uint32_t cluster = run.first; cluster <= run.last && left > 0; cluster++) {
            const std::vector<uint8_t> bytes = fat.raw_cluster_bytes(cluster);
            const uint64_t count = std::min<uint64_t>(left, bytes.size());
            std::cout.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(count));
            left -= count;
        }
    }
    if (left > 0) {
        std::cerr << "Error: " << left << " bytes missing. " << entry->chain.end << std::endl;
        return 3;
    }
    return 0;
}

int cmd_chain(FATHandler& fat, uint64_t cluster) {
    const logic::FATEntryLayout layout = fat.get_fat_entry_layout(cluster);
    if (layout.chain.runs.empty()) {
        const char* reason = layout.entry.type == fat::Free ? "free" : layout.entry.type == fat::Bad ? "bad" : "not a data cluster";
        std::cout << "Cluster " << cluster << " has no chain: " << reason << "\n";
        return 0;
    }
    print_chain(layout.chain);
    return 0;
}

// Same calls as the GUI over the whole volume
int cmd_walk(FATHandler& fat) {
    fat.boot_sector_info();
    const logic::DataAreaInfo area = fat.data_area_info();
    for (uint64_t page = 0; page < area.total_pages; page++) fat.cluster_chunk(page);

    constexpr uint32_t PAGE = 4096;
    size_t fat_entries = 0, entries = 0, deleted = 0, broken = 0;
    for (uint64_t first = 2; first < area.total_clusters + 2; first += PAGE) {
        fat_entries += fat.list_fat_entries(static_cast<uint32_t>(first), PAGE).size();
    }
    walk_directory(fat, 0, "", [&](uint32_t dir_cluster, const DirEntrySummary& entry, const std::string&) {
        const DirEntryLayout layout = fat.get_dir_entry_layout(dir_cluster, entry.index);
        entries++;
        deleted += entry.is_deleted;
        broken += layout.chain.broken;
        if (!layout.chain.runs.empty()) fat.raw_cluster_bytes(entry.first_cluster);
    });
    std::cout << "walk: entries=" << entries << " deleted=" << deleted << " broken_chains=" << broken
              << " fat_entries=" << fat_entries << " cluster_pages=" << area.total_pages << "\n";
    return 0;
}

int usage(const char* prog) {
    std::cerr << "Usage:\n"
              << "  " << prog << " <image> info\n"
              << "  " << prog << " <image> list [directory]\n"
              << "  " << prog << " <image> entry <path>\n"
              << "  " << prog << " <image> cat <path>\n"
              << "  " << prog << " <image> chain <cluster>\n"
              << "  " << prog << " <image> diff\n"
              << "  " << prog << " <image> walk\n";
    return 1;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string(argv[1]) == "--version") {
        std::cout << "fat_inspect " << NTFS_VISUALIZER_VERSION << "\n";
        return 0;
    }
    if (argc < 3) return usage(argv[0]);
    const std::string cmd = argv[2];
    const std::string arg = argc > 3 ? argv[3] : "";
    const bool needs_arg = cmd == "entry" || cmd == "cat" || cmd == "chain";
    if (needs_arg && arg.empty()) return usage(argv[0]);

    uint64_t cluster = 0;
    if (cmd == "chain") {
        try {
            cluster = std::stoull(arg, nullptr, 0);
        } catch (const std::exception&) {
            return usage(argv[0]);
        }
    }

    std::string error;
    const auto handler = FATHandler::open(argv[1], false, &error);
    if (!handler) {
        std::cerr << "Error: " << error << std::endl;
        return 2;
    }
    if (cmd == "info") return cmd_info(*handler);
    if (cmd == "list") return cmd_list(*handler, arg);
    if (cmd == "entry") return cmd_entry(*handler, arg);
    if (cmd == "cat") return cmd_cat(*handler, arg);
    if (cmd == "chain") return cmd_chain(*handler, cluster);
    if (cmd == "diff") return cmd_diff(*handler);
    if (cmd == "walk") return cmd_walk(*handler);
    return usage(argv[0]);
}
