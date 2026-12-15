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

namespace fat {

namespace {

// Validates the BPB in `sector` (the first 512 bytes of the volume), copies it
// to `bs` and works out the FAT type from the number of clusters
bool parse_boot_sector(const uint8_t* sector, size_t size, BootSector& bs, FATType& type, std::string* error,
                       const char* log_tag) {
    auto fail = [&](const std::string& message) {
        utils::set_error(error, message, log_tag);
        return false;
    };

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

    if (n_clusters < 4085) type = TYPE_12;
    else if (n_clusters < 65525) type = TYPE_16;
    else type = TYPE_32;

    if (type == TYPE_32 && bsc.max_files_root != 0) return fail("FAT32 with entries in a fixed root directory");
    if (type != TYPE_32 && bsc.max_files_root == 0) return fail("FAT12/16 without a root directory");
    return true;
}

} // namespace

bool is_fat_boot_sector(const uint8_t* sector, size_t size) {
    BootSector bs{};
    FATType type = TYPE_12;
    return parse_boot_sector(sector, size, bs, type, nullptr, nullptr);
}

bool read_boot_sector(FileSystemContext& context, std::string* error) {
    if (!std::holds_alternative<FATImage>(context.metadata)) return false;
    auto& image_meta = std::get<FATImage>(context.metadata);

    // Boot sector always at offset 0 (sector 0)
    uint8_t sector[sizeof(BootSector)];
    if (!context.reader->read_exact(0, sector, sizeof(sector))) {
        utils::set_error(error, "Could not read the boot sector", "FAT");
        return false;
    }
    BootSector bs{};
    FATType type = TYPE_12;
    if (!parse_boot_sector(sector, sizeof(sector), bs, type, error, "FAT")) return false;

    image_meta.boot_sector_info = bs;
    image_meta.type = type;
    return true;
}

BootSector get_boot_sector(FileSystemContext& context) {
    const auto& image_meta = std::get<FATImage>(context.metadata);
    return image_meta.boot_sector_info;
}

} // namespace fat
