#include "logic/fs_handler.h"

#include "fs_analyzer/core/context.h"
#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/utils/error.h"
#include "logic/fat_handler.h"
#include "logic/ntfs_handler.h"

namespace logic {

const char* FsHandler::type_name() const {
    return fs_type_name(type_);
}

ClusterChunk FsHandler::make_cluster_chunk(ClusterStatus status) {
    ClusterChunk chunk;
    chunk.start_cluster_index = status.start_cluster;
    chunk.statuses = std::move(status.clusters);
    for (auto s : chunk.statuses) {
        if (s == ClusterStatus::USED) chunk.used_clusters++;
        else if (s == ClusterStatus::BAD) chunk.bad_clusters++;
        else chunk.free_clusters++;
    }
    return chunk;
}

namespace {

std::unique_ptr<FsHandler> from_context(std::unique_ptr<FileSystemContext> context, const std::string& path,
                                        bool is_partition, std::string* error) {
    if (!context) {
        utils::set_error(error, "Could not open '" + path + "'.");
        return nullptr;
    }

    // One case per file system: its handler validates and loads the metadata
    switch (identify_filesystem(*context)) {
    case FSType::FS_NTFS:
        return NtfsHandler::create(std::move(context), path, is_partition, error);
    case FSType::FS_FAT:
        return FATHandler::create(std::move(context), path, is_partition, error);
    case FSType::FS_UNKNOWN:
        break;
    }

    utils::set_error(error, "'" + path + "' does not contain a supported file system (" + supported_filesystems() + "). "
              "Open a partition or a partition image, not a whole disk with a partition table "
              "(for example /dev/sdb1, not /dev/sdb).");
    return nullptr;
}

} // namespace

std::unique_ptr<FsHandler> open_handler(const std::string& path, bool is_partition, std::string* error) {
    std::string open_error;
    auto context = create_context(path, is_partition, &open_error);
    if (!context) {
        if (error) *error = open_error;
        return nullptr;
    }
    return from_context(std::move(context), path, is_partition, error);
}

std::unique_ptr<FsHandler> open_handler(std::unique_ptr<Reader> reader, const std::string& path,
                                        bool is_partition, std::string* error) {
    return from_context(create_context(std::move(reader)), path, is_partition, error);
}

} // namespace logic
