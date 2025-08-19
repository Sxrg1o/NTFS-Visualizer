#include "../../include/fs_analyzer/core/dispatcher.h"
#include "../../include/fs_analyzer/core/read.h"
#include "../../include/fs_analyzer/ntfs/ntfs_structures.h"

std::unique_ptr<FileSystemContext> create_context(const std::string &file_path, bool is_partition) {
    auto context = std::make_unique<FileSystemContext>();
    context->reader = ReaderFactory::createReader(is_partition);
    if(!context->reader->open(file_path)) {
        return nullptr;
    }

    // To be checked later
    context->type = FSType::FS_UNKNOWN;

    return context;
}

FSType identify_filesystem(FileSystemContext& context) {
    if(!context.reader) return FSType::FS_UNKNOWN;

    context.reader->seek(3, false);
    uint64_t oem_name;
    context.reader->read(reinterpret_cast<uint8_t*>(&oem_name), sizeof(oem_name));
    context.reader->seek(0, false);

    if(oem_name == NTFS_MAGIC) {
        context.type = FSType::FS_NTFS;
        context.metadata.emplace<NTFSImage>();
        return FSType::FS_NTFS;
    }

    return FSType::FS_UNKNOWN;
}
