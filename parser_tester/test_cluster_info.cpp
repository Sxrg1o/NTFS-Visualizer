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
#include "../include/fs_analyzer/utils/StructReader.h"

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

auto format_filetime = [](uint64_t filetime) {
    // FILETIME es el número de 100-nanosegundos intervalos desde Enero 1, 1601
    // Convertir a time_t (segundos desde epoch Unix)
    const uint64_t WINDOWS_TICK = 10000000;
    const uint64_t SEC_TO_UNIX_EPOCH = 11644473600LL;
    time_t timestamp = (filetime / WINDOWS_TICK - SEC_TO_UNIX_EPOCH);

    char buffer[30];
    struct tm* timeinfo = localtime(&timestamp);
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", timeinfo);
    return std::string(buffer);
};

void test_list_mft_entries(FileSystemContext& context, int start, int count) {
    auto [list, slots_checked] = read_entries(context, start, count);
    for(MFTEntry entry : list) {
        MFTAttr* data_attr = find_attribute(entry, ATTR_DATA, 0);
        uint64_t data_size;
        if(data_attr == nullptr) {
            data_size = 0;
        } else if(data_attr->header.resident_flag == ATTR_RESIDENT) {
            data_size = data_attr->content.resident_attr.size;
        } else {
            data_size = data_attr->content.non_resident_attr.actual_size;
        }

        std::string permissions = "";

        MFTAttr* stdinf_attr = find_attribute(entry, ATTR_STDINF, 0);
        if(stdinf_attr == nullptr)  {
            permissions = "No Permissions";
        } else {
            DataAttr data = read_data_attribute(context, stdinf_attr, 0);
            auto bytes = read_data_portion(context, data, 0, data.logical_size, entry.number);

            StandardInfoAttr stdinf;
            if (!StructReader::from_bytes_flexible(stdinf, bytes)) {
                std::cerr << "Error reading vector of bytes with flexible reader" << std::endl;
            }
            permissions = get_file_permissions_string(entry, stdinf);
        }

        std::cout << std::left << std::setw(5) << entry.number << std::setw(20) << get_file_name(context, entry) <<
            std::setw(10) << data_size << std::right << permissions << std::endl;
        for(MFTAttr &attr : entry.attrs) {
            std::cout << "  Attribute type: " << get_attr_name(context, attr.header.type) << " (" << attr.header.length << " bytes)" << " - " << attr.header.attr_id <<
                " (" << get_attr_custom_name(context, &attr, entry.number) << ") " << (attr.header.resident_flag ? " (Non-resident)" : " (Resident)") << std::endl;

            if(attr.header.type == ATTR_ATTR_LIST) {
                std::cout << "  [Attribute List Content]:" << std::endl;
                DataAttr list_data_attr = read_data_attribute(context, &attr, entry.number);
                std::vector<uint8_t> raw_content = read_data_portion(context, list_data_attr, 0, list_data_attr.logical_size, entry.number);

                std::vector<AttrListAttr> list_entries = get_attribute_list_attr(raw_content);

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

void print_stdinf(MFTEntry &entry, const std::vector<uint8_t>& data_portion) {
    StandardInfoAttr stdinf_attr;
    if(!StructReader::from_bytes_flexible(stdinf_attr, data_portion)) {
        std::cerr << "Error reading vector of bytes" << std::endl;
    }
    std::cout << " --- $StandardInformation Attribute Values ---" << std::endl;
    std::cout << "DOS Permissions: " << get_file_permissions_string(entry, stdinf_attr) << std::endl;

    std::cout << std::left << "Owner ID: " << stdinf_attr.owner_id << "\t\tSecurity ID: " << stdinf_attr.security_id << std::endl;
    std::cout << "Quota Charge: " << stdinf_attr.quota_charged << "\t\tUSN: " << stdinf_attr.usn << "\t\t Class ID: " << stdinf_attr.class_id << std::endl;
    std::cout << "Max Version: " << stdinf_attr.max_version << "\t\tVersion: " << stdinf_attr.version << std::endl;
    std::cout << "Creation Time: " << format_filetime(stdinf_attr.creation_time) << std::endl;
    std::cout << "Last Modified Time: " << format_filetime(stdinf_attr.modified_time) << std::endl;
    std::cout << "Last MFT Modified Time: " << format_filetime(stdinf_attr.mft_modified_time) << std::endl;
    std::cout << "Last Accessed Time: " << format_filetime(stdinf_attr.accessed_time) << std::endl << std::endl;
}

void print_attr_list(FileSystemContext& context, const std::vector<uint8_t>& data_portion) {
    std::cout << "  [Attribute List Content]:" << std::endl;

    std::vector<AttrListAttr> list_entries = get_attribute_list_attr(data_portion);

    for (const auto& list_entry : list_entries) {
        uint64_t mft_record_num = 0;
        memcpy(&mft_record_num, list_entry.file_reference, 6);

        std::cout << "    -> Refers to Type: " << std::setw(25) << std::left << get_attr_name(context, list_entry.type)
                    << " | Located in MFT Entry: " << mft_record_num
                    << " | ID: " << list_entry.id << std::endl;
    }
}

void print_filename(const std::vector<uint8_t>& data_portion) {
    FileNameAttr filename_attr;
}

void test_show_entry(FileSystemContext& context, uint64_t entry_num) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    MFTEntry entry = read_mft_entry(context, entry_num);

    std::cout << std::left << std::setw(5) << entry.number << std::setw(20) << get_file_name(context, entry) << std::endl;

    for(MFTAttr &attr : entry.attrs) {
        DataAttr attr_data = read_data_attribute(context, &attr, entry_num);
        std::vector<uint8_t> data_portion = read_data_portion(context, attr_data, 0, attr_data.logical_size, entry_num);
        switch (attr.header.type) {
            case ATTR_STDINF:
                print_stdinf(entry, data_portion);
                break;
            case ATTR_ATTR_LIST:
                print_attr_list(context, data_portion);
                break;
            case ATTR_FILENAME:
                print_filename(data_portion);
                break;
            case ATTR_DATA:
                //print_data(data_portion);
                break;
            default:
                std::cout << "Default message" << std::endl;
                break;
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
              << "  show_entry <entry_num>     - Shows all attribute details from an entry.\n"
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

    } else if (command == "show_entry" && argc == 4) {
        uint64_t entry_num = std::stoull(argv[3]);
        test_show_entry(*context, entry_num);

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
