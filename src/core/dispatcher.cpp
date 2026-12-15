#include "fs_analyzer/core/dispatcher.h"

#include "fs_analyzer/core/read.h"
#include "fs_analyzer/fat/boot_proc.h"
#include "fs_analyzer/ntfs/boot_proc.h"

bool is_device_path(const std::string& path) {
    return path.rfind("/dev/", 0) == 0 || path.rfind("\\\\.\\", 0) == 0;
}

namespace {

std::string open_error_message(const std::string& path, bool device, OpenError error, const std::string& text) {
    const std::string quoted = "'" + path + "'";
    switch (error) {
    case OpenError::NotFound:
        if (!device) return "The file " + quoted + " does not exist.";
#ifdef _WIN32
        return quoted + " does not exist. Use the drive letter the partition has in File Explorer, "
               "for example \\\\.\\E:";
#else
        return quoted + " does not exist. List the disks and their partitions with:\n\n"
               "    lsblk -f\n\n"
               "and open a partition (for example /dev/sdb1), not the whole disk (/dev/sdb).";
#endif
    case OpenError::PermissionDenied:
        if (!device) return "You don't have permission to read " + quoted + ".";
#ifdef _WIN32
        return "Access denied to " + quoted + ". Windows only lets administrators read a partition "
               "directly. Close NTFS Visualizer and start it again with right click > "
               "Run as administrator (the partition is still opened read-only).";
#else
        return "Permission denied for " + quoted + ". Reading a partition directly bypasses the "
               "permissions of its files, so the system only allows it to administrators. "
               "Instead of running the whole application as root, you can:\n\n"
               "- Give your user read access to this device only (until it is unplugged):\n"
               "    sudo setfacl -m u:$USER:r " + path + "\n\n"
               "- Or copy the partition into an image file and open the image:\n"
               "    sudo dd if=" + path + " of=partition.img bs=4M";
#endif
    case OpenError::Busy:
        return quoted + " is in use by another program that does not let others read it.";
    default:
        return "Could not open " + quoted + (text.empty() ? "." : ": " + text);
    }
}

/***** File system identification *****/

// Bytes read from the start of the volume and handed to every probe
constexpr size_t kProbeSize = 512;

struct FileSystemProbe {
    FSType type;
    const char* name;
    // True when the first bytes of the volume belong to this file system
    bool (*matches)(const uint8_t* sector, size_t size);
    // Puts the (still empty) metadata of the file system in the context
    void (*init_metadata)(FSMetadata& metadata);
};

// Probed in order: put the most specific signatures first
const FileSystemProbe kProbes[] = {
    {FSType::FS_NTFS, "NTFS", ntfs::is_ntfs_boot_sector, [](FSMetadata& m) { m.emplace<ntfs::NTFSImage>(); }},
    {FSType::FS_FAT32, "FAT32", fat::is_fat_boot_sector, [](FSMetadata& m) { m.emplace<fat::FATImage>(); }},
};

} // namespace

std::string describe_open_error(const std::string& path, bool is_partition, const Reader& reader) {
    return open_error_message(path, is_partition || is_device_path(path), reader.open_error(), reader.open_error_text());
}

std::unique_ptr<FileSystemContext> create_context(std::unique_ptr<Reader> reader) {
    if (!reader) return nullptr;
    auto context = std::make_unique<FileSystemContext>();
    context->reader = std::move(reader);
    context->type = FSType::FS_UNKNOWN;
    return context;
}

std::unique_ptr<FileSystemContext> create_context(const std::string& file_path, bool is_partition,
                                                  std::string* error) {
    auto context = std::make_unique<FileSystemContext>();
    context->reader = ReaderFactory::createReader(is_partition);
    if (!context->reader->open(file_path)) {
        if (error) *error = describe_open_error(file_path, is_partition, *context->reader);
        return nullptr;
    }

    // To be checked later
    context->type = FSType::FS_UNKNOWN;

    return context;
}

const char* fs_type_name(FSType type) {
    for (const FileSystemProbe& probe : kProbes) {
        if (probe.type == type) return probe.name;
    }
    return "unknown";
}

std::string supported_filesystems() {
    std::string names;
    for (const FileSystemProbe& probe : kProbes) {
        if (!names.empty()) names += ", ";
        names += probe.name;
    }
    return names;
}

FSType identify_filesystem(FileSystemContext& context) {
    context.type = FSType::FS_UNKNOWN;
    context.metadata.emplace<std::monostate>();
    if (!context.reader) return FSType::FS_UNKNOWN;

    uint8_t sector[kProbeSize] = {};
    const int64_t got = context.reader->read_at(0, sector, sizeof(sector));
    if (got <= 0) return FSType::FS_UNKNOWN;

    for (const FileSystemProbe& probe : kProbes) {
        if (probe.matches(sector, static_cast<size_t>(got))) {
            context.type = probe.type;
            probe.init_metadata(context.metadata);
            return probe.type;
        }
    }
    return FSType::FS_UNKNOWN;
}
