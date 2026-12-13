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
// Same as create_context(path...), with a reader that is already open (e.g. a
// partition opened with the system's authorization by another process)
std::unique_ptr<FileSystemContext> create_context(std::unique_ptr<Reader> reader);
// Message for the user about why `reader` could not open `path`
std::string describe_open_error(const std::string& path, bool is_partition, const Reader& reader);
FSType identify_filesystem(FileSystemContext& context);
