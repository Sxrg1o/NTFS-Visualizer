#pragma once

#include <variant>
#include <memory>
#include "read.h"
#include "../ntfs/ntfs_structures.h"

enum class FSType {
    FS_NTFS,
    FS_UNKNOWN  // etc
};

using FSMetadata = std::variant<NTFSImage, BootSector>;

struct FileSystemContext {
    std::unique_ptr<Reader> reader;
    FSType type;
    FSMetadata metadata;
};
