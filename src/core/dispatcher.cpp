#include "fs_analyzer/core/dispatcher.h"

#include "fs_analyzer/core/read.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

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

FSType identify_filesystem(FileSystemContext& context) {
    if (!context.reader) return FSType::FS_UNKNOWN;

    uint64_t oem_name = 0;
    if (!context.reader->read_exact(3, reinterpret_cast<uint8_t*>(&oem_name), sizeof(oem_name))) {
        return FSType::FS_UNKNOWN;
    }

    if (oem_name == NTFS_MAGIC) {
        context.type = FSType::FS_NTFS;
        context.metadata.emplace<NTFSImage>();
        return FSType::FS_NTFS;
    }

    return FSType::FS_UNKNOWN;
}
