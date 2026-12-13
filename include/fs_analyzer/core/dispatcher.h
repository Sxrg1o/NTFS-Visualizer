#pragma once

#include <memory>
#include <string>

#include "fs_analyzer/core/context.h"

// Opens `file_path` (an image, or a partition such as /dev/sdb1 or \\.\E:).
// On failure returns nullptr and, if `error` is given, a message for the user
// that says why and, for partitions, how to get access.
std::unique_ptr<FileSystemContext> create_context(const std::string& file_path, bool is_partition,
                                                  std::string* error = nullptr);
// True for paths that name a device rather than a file (/dev/..., \\.\...)
bool is_device_path(const std::string& path);
FSType identify_filesystem(FileSystemContext& context);
