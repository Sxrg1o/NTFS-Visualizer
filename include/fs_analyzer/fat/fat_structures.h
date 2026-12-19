#pragma once
#define FAT_STRUCT_BEGIN(name) _Pragma("pack(push, 1)") typedef struct
#define FAT_STRUCT_END(name) name; _Pragma("pack(pop)")

#include <cstdint>
#include <vector>

/* Adapted from
 * Carrier - File System Forensic Analysis Chapter 10: FAT Data Structures*/

namespace fat {
FAT_STRUCT_BEGIN(BootSectorCommon) {
    uint8_t jump_instruction[3];
    uint64_t oem_name;
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint16_t reserved_size;
    uint8_t n_fats;
    uint16_t max_files_root;    // 0 for fat32
    uint16_t total_sectors_small;   // if total sectors is too big then this is 0
    uint8_t media_type;
    uint16_t fat_size;      // in sectors, 0 for fat32
    uint16_t sectors_per_track;
    uint16_t total_heads;
    uint32_t sectors_partition;
    uint32_t total_sectors_big;     // if total sectors is too small then this is 0
} FAT_STRUCT_END(BootSectorCommon)
static_assert(sizeof(BootSectorCommon) == 36, "BootSectorCommon must be 36 bytes");

FAT_STRUCT_BEGIN(BootSector1216) {
    uint8_t drive_number;
    uint8_t unused1;
    uint8_t extboot_signature;      // 0x29
    uint32_t serial_number;
    uint8_t volume_label[11];
    uint64_t type_label;    // mostly FAT
    uint8_t unused2[448];
    uint16_t signature;     // 0xaa55
} FAT_STRUCT_END(BootSector1216)
static_assert(sizeof(BootSector1216) == 476, "BootSector1216 must be 476 bytes");

FAT_STRUCT_BEGIN(BootSector32) {
    uint32_t fat_size;
    uint16_t write_to_fat;      // bit 7 = 1, only one and idx is bits 0-3, otherwise all mirrors
    uint16_t majmin_version;
    uint32_t root_dir_cluster;
    uint16_t fsinfo_sector;
    uint16_t bootbackup_sector;
    uint8_t reserved[12];
    uint8_t drive_number;
    uint8_t unused1;
    uint8_t extboot_signature;      // 0x29
    uint32_t serial_number;
    uint8_t volume_label[11];
    uint64_t type_label;    // mostly FAT32
    uint8_t unused2[420];
    uint16_t signature;     // 0xaa55
} FAT_STRUCT_END(BootSector32)
static_assert(sizeof(BootSector32) == 476, "BootSector32 must be 476 bytes");

FAT_STRUCT_BEGIN(DirEntry) {
    uint8_t alloc_status; // Also first char of filename (0xe5 or 0x00 unallocated)
    uint8_t file_name[10];
    uint8_t attributes;
    uint8_t reserved;
    uint8_t created_time_t; // Tenth of second
    uint16_t created_time_h; // Hour, min, second
    uint16_t created_day;
    uint16_t access_day;
    uint16_t first_cluster_addr_h; // 0 for fat12/16
    uint16_t write_time;
    uint16_t write_day;
    uint16_t first_cluster_addr_l;
    uint32_t file_size;     // 0 for dir    
} FAT_STRUCT_END(DirEntry)
static_assert(sizeof(DirEntry) == 32, "DirEntry must be 32 bytes");

constexpr uint8_t FLAG_RDONLY = 0x01;
constexpr uint8_t FLAG_HIDDEN = 0x02;
constexpr uint8_t FLAG_SYSTEM = 0x04;
constexpr uint8_t FLAG_VOLABEL = 0x08;
constexpr uint8_t FLAG_LFN = 0x0F;
constexpr uint8_t FLAG_DIR = 0x10;
constexpr uint8_t FLAG_ARCH = 0x20;

// DirEntry.reserved: parts of the 8.3 name shown in lowercase (Windows NT)
constexpr uint8_t LOWER_BASE = 0x08;
constexpr uint8_t LOWER_EXT = 0x10;

FAT_STRUCT_BEGIN(LFNEntry) {
    uint8_t alloc_status;   // Also sequence number (0xe5 unallocated)
    uint16_t file_name1[5];
    uint8_t attributes;
    uint8_t reserved1;
    uint8_t checksum;
    uint16_t file_name2[6];
    uint16_t reserved2;
    uint16_t file_name3[2];
} FAT_STRUCT_END(LFNEntry)
static_assert(sizeof(LFNEntry) == 32, "LFNEntry must be 32 bytes");

constexpr uint16_t BS_MAGIC = 0xAA55;   // Boot sector signature (offset 510)

// Greater than
constexpr uint16_t fat12_eof = 0x0ff8;
constexpr uint16_t fat16_eof = 0xfff8;
constexpr uint32_t fat32_eof = 0x0ffffff8;
// Exact value
constexpr uint16_t fat12_bad = 0x0ff7;
constexpr uint16_t fat16_bad = 0xfff7;
constexpr uint32_t fat32_bad = 0x0ffffff7;

/**** Complete data structures for FAT ****/

FAT_STRUCT_BEGIN(BootSector) {
    BootSectorCommon head;
    union {
        BootSector1216 tail_1216;
        BootSector32 tail_32;
    };
} FAT_STRUCT_END(BootSector)
static_assert(sizeof(BootSector) == 512, "BootSector must be 512 bytes");

typedef enum {
    Free,
    Next,
    EOC,
    Bad,
    Reserved,   // 1, 0xFF0-0xFF6 style values or a cluster past the end
    ReadError   // The FAT could not be read (never stored on disk)
} EntryType;

struct FatEntry {
    uint32_t raw = 0;
    EntryType type = EntryType::Free;
};

typedef enum {
    TYPE_12 = 12,
    TYPE_16 = 16,
    TYPE_32 = 32
} FATType;

struct DirItem {
    DirEntry normal_entry;
    std::vector<LFNEntry> lfn_entries;
};

struct DosDateTime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;  
};

struct FATImage {
    BootSector boot_sector_info{};
    FATType type = TYPE_12;
    uint64_t total_clusters = 0;
    uint64_t fat_offset = 0;
    uint64_t fat_size_bytes = 0;
    uint64_t root_dir_offset = 0;
    uint64_t data_offset = 0;
    uint64_t cluster_size = 0;
};

}
