#include <vector>
#include <cstdint>
#include <algorithm>
#include <iconv.h>

#include "../../../include/fs_analyzer/ntfs/attrProc.h"
#include "../../../include/fs_analyzer/utils/StructReader.h"
#include "../../../include/fs_analyzer/core/read.h"
#include "../../../include/fs_analyzer/ntfs/ntfs_structures.h"

// Mapping of DOS permissions to their descriptions
std::unordered_map<uint32_t, std::string> dosPermFlags = {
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
    {STDINF_NOT_CONTENT_INDEXED, "Not indexed"},
    {STDINF_ENCRYPTED, "Encrypted"}
};

// Reading a variable-length number from a byte array
uint64_t read_var_length_number(const uint8_t* data, uint8_t size) {
    uint64_t result = 0;
    for (int i = size - 1; i >= 0; i--) {
        result = (result << 8) | data[i];
    }
    if (size > 0 && (data[size - 1] & 0x80)) {
        for (size_t i = size; i < 8; i++) {
            result |= (0xFFULL << (i * 8));
        }
    }
    return result;
}

// Finding an attribute in an MFT entry
MFTAttr* find_attribute(MFTEntry &entry, uint32_t type, uint32_t data_stream) {
    if (data_stream == 0) {
        // If not searching for a specific data stream, find the first attribute with the specified type
        for (auto &attr : entry.attrs) {
            if (attr.header.type == type) {
                return &attr;
            }
        }
        return nullptr;
    }
    // Find the attribute with the specified type and data stream
    for (auto &attr : entry.attrs) {
        if (attr.header.type == type && attr.header.attr_id == data_stream) {
            return &attr;
        }
    }

    return nullptr;
}

// Getting information about an attribute (resident or non-resident -> runs, offsets, etc.)
DataAttr read_data_attribute(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    DataAttr result;
    uint64_t entry_offset = image_meta.boot_sector_info.cluster_MFT_start *
        image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size;
    result.is_resident = attr->header.resident_flag == ATTR_RESIDENT;

    if (result.is_resident) {
        // If the attribute is resident, read the data directly
        const auto& res_data = attr->content.resident_attr;
        result.logical_size = res_data.size;
        result.resident_offset = attr->offset + res_data.offset;
    } else {
        // If the attribute is non-resident, read the runs
        const auto& non_res_data = attr->content.non_resident_attr;
        result.logical_size = non_res_data.actual_size;

        context.reader->seek(entry_offset + attr->offset + non_res_data.offset, false);

        uint64_t absolute_cluster_offset = 0;
        uint64_t total_clusters = (non_res_data.VCN_end - non_res_data.VCN_start + 1);  // Number of clusters to read
        uint64_t clusters_read = 0;

        while (clusters_read < total_clusters) {
            uint8_t header;
            context.reader->read(&header, sizeof(uint8_t));

            if (header == 0) break;

            // First byte of the run contains the offset length (4 bits) and the length length (4 bits) in bytes
            uint8_t offset_length = (header & 0xF0) >> 4;
            uint8_t length_length = header & 0x0F;

            DataRun run;

            std::vector<uint8_t> length_bytes(length_length);
            context.reader->read(length_bytes.data(), length_length);
            run.cluster_count = read_var_length_number(length_bytes.data(), length_length);

            if (clusters_read + run.cluster_count > total_clusters) {
                run.cluster_count = total_clusters - clusters_read;
            }

            if (offset_length > 0) {
                std::vector<uint8_t> offset_bytes(offset_length);
                context.reader->read(offset_bytes.data(), offset_length);
                int64_t relative_offset = read_var_length_number(offset_bytes.data(), offset_length);
                absolute_cluster_offset += relative_offset;
                run.cluster_offset = absolute_cluster_offset;
                run.is_sparse = false;
            } else {
                run.cluster_offset = 0;
                run.is_sparse = true;
            }

            result.runs.push_back(run);
            clusters_read += run.cluster_count;
        }
    }

    return result;
}

// Reading a portion of data from an attribute
std::vector<uint8_t> read_data_portion(FileSystemContext& context, const DataAttr& attr, uint64_t offset, uint64_t size, uint64_t entry_number) {
    std::vector<uint8_t> result;
    auto &image_meta = std::get<NTFSImage>(context.metadata);

    uint64_t real_size = size;
    if(offset + real_size > attr.logical_size) {
        real_size = attr.logical_size - offset;
    }

    result.resize(real_size);
    uint64_t entry_offset = image_meta.boot_sector_info.cluster_MFT_start *
        image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size;

    if (attr.is_resident) {
        // If the attribute is resident, read the data directly from the MFT entry
        context.reader->seek(entry_offset + attr.resident_offset + offset, false);
        context.reader->read(result.data(), real_size);
    } else {
        // If the attribute is non-resident, read the data from the clusters in the run list
        uint64_t bytes_per_cluster = image_meta.boot_sector_info.bytes_x_sector * image_meta.boot_sector_info.sectors_x_cluster;
        uint64_t start_cluster = offset / bytes_per_cluster;

        uint64_t current_cluster = 0;
        uint64_t bytes_read = 0;

        for (const auto& run : attr.runs) {
            if (current_cluster + run.cluster_count > start_cluster) {
                uint64_t cluster_offset = start_cluster - current_cluster;
                uint64_t run_offset = cluster_offset * bytes_per_cluster;
                uint64_t data_offset = offset - (start_cluster * bytes_per_cluster);

                uint64_t available_bytes = run.cluster_count * bytes_per_cluster - run_offset;
                uint64_t bytes_to_read = std::min(real_size - bytes_read, available_bytes);

                if (!run.is_sparse) {
                    uint64_t base_offset = run.cluster_offset * bytes_per_cluster + run_offset;
                    context.reader->seek(base_offset + data_offset, false);
                    context.reader->read(result.data() + bytes_read, bytes_to_read);
                } else {
                    std::fill_n(result.data() + bytes_read, bytes_to_read, 0);      // If sparse, fill with 0s
                }

                bytes_read += bytes_to_read;
                if (bytes_read >= real_size) break;
            }
            current_cluster += run.cluster_count;
        }
    }

    return result;
}

// Getting the name of a file from an MFT entry using $FILE_NAME attribute
std::string get_file_name(FileSystemContext& context, MFTEntry& entry) {
    MFTAttr* filename_attr = find_attribute(entry, ATTR_FILENAME, 0);
    if (!filename_attr) {
        return "";
    }

    if (filename_attr->header.resident_flag == ATTR_RESIDENT) {
        auto& image_meta = std::get<NTFSImage>(context.metadata);
        uint64_t name_offset = filename_attr->offset + filename_attr->content.resident_attr.offset;

        uint64_t absolute_offset = image_meta.boot_sector_info.cluster_MFT_start * image_meta.boot_sector_info.bytes_x_sector *
                                    image_meta.boot_sector_info.sectors_x_cluster + entry.number * image_meta.entry_size + name_offset;

        context.reader->seek(absolute_offset, false);

        FileNameAttr file_name_struct;
        if (!StructReader::read(file_name_struct, context.reader.get())) {
            return "[Error al leer struct FileName]";
        }

        std::vector<uint8_t> name_buffer(file_name_struct.name_length * sizeof(uint16_t));
        context.reader->read(name_buffer.data(), name_buffer.size());

        try {
            return convert_encoding_iconv(name_buffer, "UTF-16LE", "UTF-8");
        } catch (const std::runtime_error& e) {
            return std::string("[Error de conversion: ") + e.what() + "]";
        }
    }

    return "";
}

/*** Processing specific attributes ***/

// Getting the name of an attribute based on its type
std::string get_attr_name(FileSystemContext& context, uint32_t type) {
    auto &image_meta = std::get<NTFSImage>(context.metadata);
    auto it = image_meta.attribute_definitions.find(type);
    if (it != image_meta.attribute_definitions.end()) {
        return it->second.name;
    }
    std::stringstream ss;
    ss << "0x" << std::hex << std::uppercase << type;
    return ss.str();
}

// Getting a string with the file permissions based on the DOS permissions
std::string get_file_permissions_string(MFTEntry& entry, StandardInfoAttr stdinf) {
    uint32_t perms = stdinf.dos_perms;
    std::string result;
    for (const auto& [flag, name] : dosPermFlags) {
        if (perms & flag) {
            if (!result.empty()) result += " ";
            result += name;
        }
    }
    if(entry.header.flags & MFT_DIR) result += " Directory";
    return result.empty() ? "None" : result;
}

// Processing $STANDARD_INFORMATION attribute
StandardInfoAttr get_stdinf_data(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    DataAttr data = read_data_attribute(context, attr, 0);
    auto bytes = read_data_portion(context, data, 0, data.logical_size, entry_number);

    StandardInfoAttr result;
    if (!StructReader::from_bytes_flexible(result, bytes)) {
        std::cerr << "Error reading vector of bytes with flexible reader" << std::endl;
        return {};
    }

    return result;
}

// Get attribute custom name
std::string get_attr_custom_name(FileSystemContext& context, MFTAttr* attr, uint64_t entry_number) {
    int name_length = attr->header.name_length;
    if (name_length == 0) {
        return "";
    }

    auto& image_meta = std::get<NTFSImage>(context.metadata);
    int name_offset = attr->header.name_off;

    uint64_t absolute_offset = image_meta.boot_sector_info.cluster_MFT_start * image_meta.boot_sector_info.bytes_x_sector *
            image_meta.boot_sector_info.sectors_x_cluster + entry_number * image_meta.entry_size + attr->offset + name_offset;

    context.reader->seek(absolute_offset, false);

    std::vector<uint8_t> name_buffer(name_length * sizeof(uint16_t));
    context.reader->read(name_buffer.data(), name_buffer.size());

    try {
        return convert_encoding_iconv(name_buffer, "UTF-16LE", "UTF-8");
    } catch (const std::runtime_error& e) {
        return std::string("[Error de conversion: ") + e.what() + "]";
    }
}

// Finding an attribute in an MFT entry given its name
MFTAttr* find_attr_name(FileSystemContext& context, MFTEntry &entry, uint32_t type, std::string name) {
    if (name == "") {
        // If not searching for a specific name, find the first attribute with the specified type
        for (auto &attr : entry.attrs) {
            if (attr.header.type == type) {
                return &attr;
            }
        }
        return nullptr;
    }
    // Find the attribute with the specified type and name
    for (auto &attr : entry.attrs) {
        if (attr.header.type == type && get_attr_custom_name(context, &attr, entry.number) == name) {
            return &attr;
        }
    }

    return nullptr;
}

std::vector<AttrListAttr> get_attribute_list_attr(const std::vector<uint8_t>& raw_content) {
    std::vector<AttrListAttr> entries;

    if (raw_content.empty()) return entries;

    size_t offset = 0;
    while (offset < raw_content.size()) {
        AttrListAttr current_entry;
        if (!StructReader::from_bytes(current_entry, raw_content, offset)) {
            std::cerr << "Error parsing an entry in ATTRIBUTE_LIST. Stopping list parse." << std::endl;
            break;
        }
        if (current_entry.length == 0) {
            std::cerr << "Warning: Zero-length entry found in ATTRIBUTE_LIST. Stopping list parse." << std::endl;
            break;
        }
        entries.push_back(current_entry);
        offset += current_entry.length;
    }

    return entries;
}

std::string convert_encoding_iconv(const std::vector<uint8_t>& input_bytes, const char* from_encoding, const char* to_encoding) {
    iconv_t cd = iconv_open(to_encoding, from_encoding);
    if (cd == (iconv_t)-1) {
        throw std::runtime_error("iconv_open failed: No se pudo iniciar la conversión.");
    }

    char* in_buf = reinterpret_cast<char*>(const_cast<uint8_t*>(input_bytes.data()));
    size_t in_bytes_left = input_bytes.size();

    size_t out_buffer_size = in_bytes_left * 2 + 1;
    std::vector<char> out_vector(out_buffer_size);
    char* out_buf = out_vector.data();
    size_t out_bytes_left = out_buffer_size;

    size_t result = iconv(cd, &in_buf, &in_bytes_left, &out_buf, &out_bytes_left);
    iconv_close(cd);

    if (result == (size_t)-1) {
        throw std::runtime_error(std::string("iconv failed: ") + strerror(errno));
    }

    return std::string(out_vector.data(), out_buffer_size - out_bytes_left);
}
