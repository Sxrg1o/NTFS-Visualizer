#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "logic/fs_handler.h"
#include "logic/fat_models.h"

namespace logic {

class FATHandler : public FsHandler {
public:
    // Opens and validates an FAT image (or a raw partition when
    // `is_partition`). Returns nullptr and fills `error` on failure. The GUI
    // uses open_handler(), which accepts any supported file system.
    static std::unique_ptr<FATHandler> open(const std::string& path, bool is_partition, std::string* error);
    // Loads the metadata of a context already identified as FAT
    static std::unique_ptr<FATHandler> create(std::unique_ptr<FileSystemContext> context, const std::string& path,
                                               bool is_partition, std::string* error);

    BootSectorInfo boot_sector_info() override;
    DataAreaInfo data_area_info() override;
    ClusterChunk cluster_chunk(uint64_t page) override;
    std::vector<uint8_t> raw_cluster_bytes(uint64_t cluster_number) override;
    uint64_t cluster_byte_offset(uint64_t cluster_number) const override;

    // Size of one FAT entry in bits: 12, 16 or 32
    uint32_t entry_bits() const;
    // Compared when the volume is opened
    const FATCopiesInfo& fat_copies() const { return copies_; }
    // Rows of the FAT table: entry i is the one of cluster first_cluster + i
    std::vector<FATEntrySummary> list_fat_entries(uint32_t first_cluster, uint32_t count);
    // Detail of one entry, with the chain that continues from it
    FATEntryLayout get_fat_entry_layout(uint64_t cluster);

    // Contents of the directory that starts at first_cluster
    std::vector<DirEntrySummary> list_directory(uint32_t first_cluster);
    // Detail of the entry index of that directory
    DirEntryLayout get_dir_entry_layout(uint32_t dir_cluster, uint32_t index);

private:
    FATHandler(const std::string& path, bool is_partition) : FsHandler(FSType::FS_FAT, path, is_partition) {}

    std::unique_ptr<FileSystemContext> context_;
    DataAreaInfo data_area_;
    FATCopiesInfo copies_;
    std::mutex mutex_;
};

}