#pragma once

#include <memory>
#include <variant>

#include "fs_analyzer/core/read.h"
#include "fs_analyzer/ntfs/ntfs_structures.h"
#include "fs_analyzer/fat/fat_structures.h"

// File systems the parser knows. A new one also needs its metadata type in
// FSMetadata and an entry in the probe table of dispatcher.cpp.
enum class FSType {
    FS_UNKNOWN,
    FS_NTFS,
    FS_FAT32
};

// Metadata of the identified file system. std::monostate until
// identify_filesystem() recognizes it.
using FSMetadata = std::variant<std::monostate, ntfs::NTFSImage, fat::FATImage>;

struct FileSystemContext {
    std::unique_ptr<Reader> reader;
    FSType type = FSType::FS_UNKNOWN;
    FSMetadata metadata;
};
