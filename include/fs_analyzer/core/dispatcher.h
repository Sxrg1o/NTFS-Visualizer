#pragma once

#include <memory>
#include <string>

#include "fs_analyzer/core/context.h"

std::unique_ptr<FileSystemContext> create_context(const std::string& file_path, bool is_partition);
FSType identify_filesystem(FileSystemContext& context);
