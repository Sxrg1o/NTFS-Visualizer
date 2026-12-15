#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fs_analyzer/core/context.h"
#include "logic/models.h"

namespace logic {

// What the GUI needs from any file system: the views every file system has
// (boot sector and data area). Each file system implements it in its own
// handler (NtfsHandler...), which adds the methods of its specific views.
// Implementations must be safe to call from worker threads.
class FsHandler {
public:
    virtual ~FsHandler() = default;
    FsHandler(const FsHandler&) = delete;
    FsHandler& operator=(const FsHandler&) = delete;

    const std::string& path() const { return path_; }
    bool is_partition() const { return is_partition_; }
    FSType type() const { return type_; }
    // Display name of the file system ("NTFS"...)
    const char* type_name() const;

    // Boot sector tab: decoded fields and raw bytes
    virtual BootSectorInfo boot_sector_info() = 0;

    // Data area tab: clusters are shown in pages of `clusters_per_page`
    virtual DataAreaInfo data_area_info() = 0;
    virtual ClusterChunk cluster_chunk(uint64_t page) = 0;
    virtual std::vector<uint8_t> raw_cluster_bytes(uint64_t cluster_number) = 0;
    // Position of a cluster in the volume, in bytes
    virtual uint64_t cluster_byte_offset(uint64_t cluster_number) const = 0;

protected:
    FsHandler(FSType type, std::string path, bool is_partition)
        : type_(type), path_(std::move(path)), is_partition_(is_partition) {}

    static ClusterChunk make_cluster_chunk(ClusterStatus status);

private:
    FSType type_;
    std::string path_;
    bool is_partition_;
};

// Opens `path` (an image, or a partition when `is_partition`), identifies its
// file system and returns the handler for it. Returns nullptr and fills
// `error` with a message for the user on failure.
std::unique_ptr<FsHandler> open_handler(const std::string& path, bool is_partition, std::string* error);
// Same, from a reader that is already open (`path` is only used in messages)
std::unique_ptr<FsHandler> open_handler(std::unique_ptr<Reader> reader, const std::string& path,
                                        bool is_partition, std::string* error);

} // namespace logic
