#pragma once

#include <algorithm>
#include <string>
#include <memory>

#include "fs_analyzer/core/context.h"

std::unique_ptr<FileSystemContext> create_context(const std::string& file_path, bool is_partition);
FSType identify_filesystem(FileSystemContext& context);
