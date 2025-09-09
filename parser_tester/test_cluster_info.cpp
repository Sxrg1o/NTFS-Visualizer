#include <iostream>
#include <iomanip>
#include <memory>
#include <cstring>

#include "../include/fs_analyzer/core/context.h"
#include "../include/fs_analyzer/core/dispatcher.h"
#include "../include/fs_analyzer/ntfs/ntfs_structures.h"
#include "../include/fs_analyzer/ntfs/entryProc.h"
#include "../include/fs_analyzer/ntfs/attrProc.h"
#include "../include/fs_analyzer/utils/HexPrinter.h"
#include "../include/fs_analyzer/ntfs/clusterProc.h"
#include "../include/fs_analyzer/ntfs/bootProc.h"
#include "../include/fs_analyzer/ntfs/idxProc.h"

/** Comentar líneas referentes a pybind para compilar **/

std::unique_ptr<FileSystemContext> initialize(const std::string& image_path) {
    auto context = create_context(image_path, false);
    if (!context) {
        std::cerr << "Error: Couldn't open image '" << image_path << "'" << std::endl;
        return nullptr;
    }

    if (identify_filesystem(*context) != FSType::FS_NTFS) {
        std::cerr << "Error: Image is not a valid NTFS filesystem." << std::endl;
        return nullptr;
    }

    std::cout << "NTFS image identified correctly." << std::endl;

    if (!read_boot_sector(*context)) {
        std::cerr << "Error: Couldn't read Boot Sector." << std::endl;
        return nullptr;
    }
    std::cout << "Boot Sector read and processed." << std::endl;

    get_volume_info(*context);
    get_attr_def_info(*context);
    std::cout << "$VolumeInfo and $AttrDef loaded." << std::endl;

    return context;
}

void test_list_mft_entries(FileSystemContext& context, int start, int count) {
    auto [list, slots_checked] = read_entries(context, start, count);
    for(MFTEntry entry : list) {
        /*auto format_filetime = [](uint64_t filetime) {
            // FILETIME es el número de 100-nanosegundos intervalos desde Enero 1, 1601
            // Convertir a time_t (segundos desde epoch Unix)
            const uint64_t WINDOWS_TICK = 10000000;
            const uint64_t SEC_TO_UNIX_EPOCH = 11644473600LL;
            time_t timestamp = (filetime / WINDOWS_TICK - SEC_TO_UNIX_EPOCH);

            char buffer[30];
            struct tm* timeinfo = localtime(&timestamp);
            strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", timeinfo);
            return std::string(buffer);
        };*/
        MFTAttr* data_attr = find_attribute(entry, ATTR_DATA, 0);
        uint64_t data_size;
        if(data_attr == nullptr) {
            data_size = 0;
        } else if(data_attr->header.resident_flag == ATTR_RESIDENT) {
            data_size = data_attr->content.resident_attr.size;
        } else {
            data_size = data_attr->content.non_resident_attr.actual_size;
        }

        std::cout << std::left << std::setw(5) << entry.number << std::setw(20) << get_file_name(context, entry) <<
            std::setw(10) << data_size << std::right << get_file_permissions_string(context, entry) << std::endl;
        for(MFTAttr &attr : entry.attrs) {
            std::cout << "  Attribute type: " << get_attr_name(context, attr.header.type) << " - " << attr.header.attr_id <<
                " (" << get_attr_custom_name(context, &attr, entry.number) << ") " << (attr.header.resident_flag ? " (Non-resident)" : " (Resident)") << std::endl;

            if(attr.header.type == ATTR_ATTR_LIST) {
                std::cout << "  [Attribute List Content]:" << std::endl;

                std::vector<AttrListAttr> list_entries = get_attribute_list_attr(context, &attr, entry.number);

                for (const auto& list_entry : list_entries) {
                    uint64_t mft_record_num = 0;
                    memcpy(&mft_record_num, list_entry.file_reference, 6);

                    std::cout << "    -> Refers to Type: " << std::setw(25) << std::left << get_attr_name(context, list_entry.type)
                                << " | Located in MFT Entry: " << mft_record_num
                                << " | ID: " << list_entry.id << std::endl;
                }
            }

            if(attr.header.resident_flag) {
                DataAttr data_attribute_info = read_data_attribute(context, &attr, entry.number);
                std::cout << "Cluster List:" << std::endl;
                for (const auto& run : data_attribute_info.runs) {
                    if (run.is_sparse) {
                        std::cout << "[Sparse Data]: " << run.cluster_count << " clusters (no allocated)" << std::endl;
                        continue;
                    }

                    for (uint64_t i = 0; i < run.cluster_count; ++i) {
                        if(i % 8 == 0 && i != 0) {
                            std::cout << std::endl;
                        }
                        uint64_t absolute_cluster = run.cluster_offset + i;
                        std::cout << absolute_cluster << " ";
                    }
                    std::cout << std::endl;
                }
            }
        }
        std::cout << std::endl;
    }
}

void test_show_entry_data(FileSystemContext& context, uint64_t entry_num) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    MFTEntry entry = read_mft_entry(context, entry_num);
    MFTAttr* data_attr = find_attribute(entry, ATTR_DATA, 0);  // Just for testing
    if (!data_attr) {
        std::cerr << "No attribute found in entry " << entry_num << std::endl;
        return;
    }

    DataAttr data = read_data_attribute(context, data_attr, entry_num);

    std::cout << "Entry number: " << entry_num << std::endl;
    std::cout << "Attribute type: $DATA" << std::endl;      // Just for testing
    std::cout << "Resident: " << (data.is_resident ? "Yes" : "No") << std::endl;
    std::cout << "Logical size: " << data.logical_size << " bytes" << std::endl;

    std::vector<uint8_t> data_portion = read_data_portion(context, data, 0, data.logical_size, entry_num);
    std::cout << "\nData content (hex):\n";
    for (size_t i = 0; i < data_portion.size(); ++i) {
        if (i > 0 && i % 16 == 0) std::cout << std::endl;
        std::cout << std::hex << std::setw(2) << std::setfill('0')
                  << static_cast<int>(data_portion[i]) << " ";
    }
    std::cout << std::dec << std::endl;
    std::cout << "\nData content (ascii):\n";
    for (size_t i = 0; i < data_portion.size(); ++i) {
        if (i > 0 && i % 80 == 0) std::cout << std::endl;
        std::cout << static_cast<char>(data_portion[i]);
    }
    std::cout << std::dec << std::endl;

    if (!data.is_resident && !data.runs.empty()) {
        std::cout << "\nRun list information:\n";
        for (const auto& run : data.runs) {
            std::cout << "VCN Start/End: " << data_attr->content.non_resident_attr.VCN_start << "/" << data_attr->content.non_resident_attr.VCN_end << std::endl;
            std::cout << "Non-resident data offset: " << data_attr->content.non_resident_attr.offset << std::endl;
            std::cout << " Cluster count: " << run.cluster_count
                      << ", Offset: " << run.cluster_offset << std::endl;
            uint64_t start_cluster = run.cluster_offset / image_meta.boot_sector_info.bytes_x_sector / image_meta.boot_sector_info.sectors_x_cluster;
            std::cout << " Clusters: ";
            for(uint64_t i = 0; i < run.cluster_count; i++) {
                std::cout << start_cluster << " ";
                start_cluster++;
            }
            std::cout << ", Sparse: " << (run.is_sparse ? "Yes" : "No") << std::endl;
        }
    }
}

void print_node(const IdxNode& node) {
    for(const IdxEntry& entry : node.entries) {
        // File ref as a integer
        uint64_t file_ref_val = 0;
        for(int i = 0; i < 6; i++) {
            file_ref_val |= static_cast<uint64_t>(entry.head.file_ref[i]) << (i * 8);
        }
        std::cout << "File ref: " << file_ref_val << " Length: " << entry.head.length_stream << std::endl;
        if(entry.head.length_stream > 0) {
            std::cout << "Entry content: " << std::endl;
            HexPrinter::print(entry.content);
            std::cout << std::endl;
        }
        std::cout << std::endl;
        if(entry.child != nullptr) {
            std::cout << "Child node:" << std::endl;
            std::cout << entry.child->entries[0].head.file_ref << std::endl;
            print_node(*entry.child);
        }
    }
}

void test_show_index(FileSystemContext& context, uint64_t entry_num) {
    IdxRoot root = get_index(context, entry_num, "$I30");
    IdxNode root_node = root.node;
    print_node(root_node);
}

void test_show_cluster_status(FileSystemContext& context, uint64_t chunk) {
    ClusterStatus status = analyze_clusters(context, chunk);
    std::cout << "Cluster status:\n";
    int i = 0;
    for(auto &cluster : status.clusters) {
        if(i % 64 == 0 && i != 0) std::cout << std::endl;
        std::cout << cluster << " ";
        i++;
    }
    std::cout << std::endl;
}

void print_usage(const char* prog_name) {
    std::cerr << "Usage: " << prog_name << " <file_path> <cmd> [args...]\n\n"
              << "Commands:\n"
              << "  list_mft <start> <N>            - Lists N MFT entries starting from <start>.\n"
              << "  show_entry_data <entry_num>     - Shows details of $Data attribute from an entry.\n"
              << "  show_index <entry_num>          - Processes the index of an entry (dirs only).\n"
              << "  show_cluster_status             - Shows the status of all clusters.\n"
              << std::endl;
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }

    std::string image_path = argv[1];
    std::string command = argv[2];

    auto context = initialize(image_path);
    if (!context) {
        return 1;
    }

    if (command == "list_mft" && argc == 5) {
        int count = std::stoi(argv[3]);
        int start = std::stoi(argv[4]);
        test_list_mft_entries(*context, count, start);

    } else if (command == "show_entry_data" && argc == 4) {
        uint64_t entry_num = std::stoull(argv[3]);
        test_show_entry_data(*context, entry_num);

    } else if (command == "show_index" && argc == 4) {
        uint64_t entry_num = std::stoull(argv[3]);
        test_show_index(*context, entry_num);

    } else if (command == "show_cluster_status" && argc == 4) {
        uint64_t chunk = std::stoull(argv[3]);
        test_show_cluster_status(*context, chunk);

    } else {
        std::cerr << "Error: Command or arguments invalid." << std::endl;
        print_usage(argv[0]);
        return 1;
    }

    return 0;
}
