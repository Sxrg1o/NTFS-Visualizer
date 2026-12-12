#pragma once

#include <memory>
#include <variant>

#include "fs_analyzer/core/read.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"

enum class FSType {
    FS_NTFS,
    FS_UNKNOWN  // etc
};

using FSMetadata = std::variant<NTFSImage>;

struct FileSystemContext {
    std::unique_ptr<Reader> reader;
    FSType type = FSType::FS_UNKNOWN;
    FSMetadata metadata;
};
