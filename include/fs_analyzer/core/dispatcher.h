#pragma once

#include <algorithm>
#include <string>
#include <memory>

#include "context.h"

std::unique_ptr<FileSystemContext> createFileSystemContext(const std::string& file_path, bool is_partition);
FSType identify_filesystem(FileSystemContext& context);
