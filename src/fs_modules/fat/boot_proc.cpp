// We need reserved area size (location is sector 0)
// Fat32 may have many sectors
// FAT area has one or more FATs, FAT * sizeof FAT
// Data area, sector after fat area, size = total sectors - start sector address

// For type of fat check number of clusters
// ( (num_entries_root*32) + (bytes_per_sector-1) ) / bytes_per_sector = rootdir_size
// 0 for fat32
// result = total_sectors - reserved_sectors - num_fat * fat_size - rootdir_size
// result / sectors_per_cluster
// result < 4085 - FAT12
// 4085 <= result < 65525 - FAT16
// 65525 <= result - FAT32

#include "fs_analyzer/fat/boot_proc.h"
#include "fs_analyzer/fat/fat_structures.h"
#include "fs_analyzer/utils/struct_reader.h"
#include "fs_analyzer/utils/error.h"
#include "fs_analyzer/utils/bits.h"

#include <algorithm>

namespace fat {

namespace {

// Validates the BPB and computes the volume geometry
bool parse_boot_sector(const uint8_t* sector, size_t size, FATImage& image, std::string* error, const char* log_tag) {
    auto fail = [&](const std::string& message) {
        utils::set_error(error, message, log_tag);
        return false;
    };

    BootSector bs{};
    if (!StructReader::from_bytes(bs, sector, size)) return fail("The boot sector is incomplete");
    const BootSectorCommon& bsc = bs.head;

    if (bs.tail_32.signature != BS_MAGIC) return fail("Boot sector signature 0xAA55 not found");
    if (bsc.bytes_per_sector < 512 || bsc.bytes_per_sector > 4096 || !utils::is_power_of_two(bsc.bytes_per_sector)) {
        return fail("Invalid bytes per sector: " + std::to_string(bsc.bytes_per_sector));
    }
    if (!utils::is_power_of_two(bsc.sectors_per_cluster)) {
        return fail("Sectors per cluster is not a power of 2: " + std::to_string(bsc.sectors_per_cluster));
    }
    if (bsc.n_fats < 1 || bsc.n_fats > 8) return fail("Invalid number of FATs: " + std::to_string(bsc.n_fats));
    if (bsc.reserved_size == 0) return fail("There are no reserved sectors");

    const uint64_t fat_size = bsc.fat_size != 0 ? bsc.fat_size : bs.tail_32.fat_size;
    if (fat_size == 0) return fail("Invalid FAT size: 0");
    const uint64_t total_sectors = bsc.total_sectors_small != 0 ? bsc.total_sectors_small : bsc.total_sectors_big;
    if (total_sectors == 0) return fail("Invalid total sectors: 0");
    const uint64_t root_dir_size = (uint64_t{bsc.max_files_root} * 32 + bsc.bytes_per_sector - 1) / bsc.bytes_per_sector;
    const uint64_t overhead = bsc.reserved_size + bsc.n_fats * fat_size + root_dir_size;
    if (overhead >= total_sectors) return fail("The FATs and the root directory do not fit in the volume");
    const uint64_t n_clusters = (total_sectors - overhead) / bsc.sectors_per_cluster;

    FATType type;
    if (n_clusters < 4085) type = TYPE_12;
    else if (n_clusters < 65525) type = TYPE_16;
    else type = TYPE_32;

    if (type == TYPE_32 && bsc.max_files_root != 0) return fail("FAT32 with entries in a fixed root directory");
    if (type != TYPE_32 && bsc.max_files_root == 0) return fail("FAT12/16 without a root directory");

    uint64_t active_fat = 0;
    if (type == TYPE_32 && (bs.tail_32.write_to_fat & 0x80)) {
        active_fat = bs.tail_32.write_to_fat & 0x0F;
        if (active_fat >= bsc.n_fats) return fail("Active FAT " + std::to_string(active_fat) + " does not exist");
    }

    const uint64_t bps = bsc.bytes_per_sector;
    image.boot_sector_info = bs;
    image.type = type;
    image.total_clusters = n_clusters;
    image.fat_offset = (bsc.reserved_size + active_fat * fat_size) * bps;
    image.fat_size_bytes = fat_size * bps;
    image.data_offset = overhead * bps;
    image.cluster_size = bsc.sectors_per_cluster * bps;

    const uint64_t fat_entries = image.fat_size_bytes * 8 / type;
    if (fat_entries < 2) return fail("The FAT has no entries for data clusters");
    image.total_clusters = std::min(image.total_clusters, fat_entries - 2);

    if (type == TYPE_32) {
        const uint32_t root = bs.tail_32.root_dir_cluster;
        if (root < 2 || root > image.total_clusters + 1) return fail("Invalid root directory cluster: " + std::to_string(root));
        image.root_dir_offset = image.data_offset + (root - 2) * image.cluster_size;
    } else {
        // FAT12/16: fixed 
        image.root_dir_offset = (bsc.reserved_size + bsc.n_fats * fat_size) * bps;
    }
    return true;
}

} // namespace

bool is_fat_boot_sector(const uint8_t* sector, size_t size) {
    FATImage image;
    return parse_boot_sector(sector, size, image, nullptr, nullptr);
}

bool read_boot_sector(FileSystemContext& context, std::string* error) {
    if (!std::holds_alternative<FATImage>(context.metadata)) return false;

    // Boot sector always at offset 0 (sector 0)
    uint8_t sector[sizeof(BootSector)];
    if (!context.reader->read_exact(0, sector, sizeof(sector))) {
        utils::set_error(error, "Could not read the boot sector", "FAT");
        return false;
    }

    FATImage image;
    if (!parse_boot_sector(sector, sizeof(sector), image, error, "FAT")) return false;
    std::get<FATImage>(context.metadata) = image;
    return true;
}

BootSector get_boot_sector(FileSystemContext& context) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    return image_meta.boot_sector_info;
}

bool initialize(FileSystemContext& context, std::string* error) {
    if (!read_boot_sector(context, error)) return false;
    return true;
}

} // namespace fat
