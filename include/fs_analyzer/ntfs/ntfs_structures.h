#pragma once
#include <optional>
#define NTFS_STRUCT_BEGIN(name) _Pragma("pack(push, 1)") typedef struct
#define NTFS_STRUCT_END(name) name; _Pragma("pack(pop)")

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ntfs {

/* Adapted from
 * Carrier - File System Forensic Analysis Chapter 13: NTFS Data Structures
 * and The Sleuth Kit source code (tsk/fs/tsk_ntfs.h) */

constexpr uint64_t NTFS_MAGIC = 0x202020205346544E; // "NTFS    "

// Multi-sector transfer protection (fixups) always works on 512-byte blocks,
// regardless of the physical sector size of the volume.
constexpr uint32_t NTFS_FIXUP_BLOCK = 512;

/* Boot Sector: First 16 sectors reserved */

NTFS_STRUCT_BEGIN(BootSector) {
    uint8_t jump_instruction[3];
    uint64_t oem_name;
    uint16_t bytes_x_sector;
    uint8_t sectors_x_cluster;      // Values > 0x80 encode 2^(256 - value) (clusters > 64 KiB)
    uint16_t reserved_sectors;
    uint8_t unused1[5];
    uint8_t media_descriptor;
    uint8_t unused2[18];
    uint64_t sectors_x_volume;
    uint64_t cluster_MFT_start;
    uint64_t cluster_MFTMirr_start;
    uint8_t entry_size;             // Signed: >0 clusters, <0 2^(-value) bytes
    uint8_t unused3[3];
    uint8_t index_size;             // Same encoding as entry_size
    uint8_t unused4[3];
    uint64_t serial_number;
    uint32_t unused5;               // Checksum (unused)
    uint8_t boot_code[426];
    uint16_t signature;
} NTFS_STRUCT_END(BootSector)
static_assert(sizeof(BootSector) == 512, "BootSector must be 512 bytes");

constexpr uint32_t BS_MAGIC = 0xAA55; // Signature

/* Basic MFT entry (File Record Segment header) */

NTFS_STRUCT_BEGIN(MFTEntryHeader) {
    uint32_t signature;
    uint16_t fixup_off;             // Offset of the update sequence array
    uint16_t fixup_entries;         // Number of entries (including the sequence number itself)
    uint64_t LSN;                   // $LogFile Sequence Number
    uint16_t sequence_value;
    uint16_t link_count;
    uint16_t first_attr_off;
    uint16_t flags;
    uint32_t used_size;
    uint32_t alloc_size;
    uint64_t base_reference;        // 48-bit entry number + 16-bit sequence
    uint16_t next_attr_id;
    uint16_t padding;               // NTFS 3.1+ only
    uint32_t record_number;         // NTFS 3.1+ only (valid when fixup_off >= 48)
} NTFS_STRUCT_END(MFTEntryHeader)
static_assert(sizeof(MFTEntryHeader) == 48, "MFTEntryHeader must be 48 bytes");

constexpr uint32_t MFT_MAGIC = 0x454c4946; // "FILE"
constexpr uint32_t MFT_MAGIC_BAD = 0x44414142; // "BAAD"
constexpr uint32_t MFT_INUSE = 0x0001;
constexpr uint32_t MFT_DIR = 0x0002;

// Parts of an MFT reference: 48-bit entry number + 16-bit sequence number
constexpr uint64_t mft_ref_entry(uint64_t ref) { return ref & 0x0000FFFFFFFFFFFFULL; }
constexpr uint16_t mft_ref_seq(uint64_t ref) { return static_cast<uint16_t>(ref >> 48); }

constexpr uint32_t MDF_MFT = 0x0;
constexpr uint32_t MDF_MFTMIRR = 0x1;
constexpr uint32_t MDF_LOG = 0x2;
constexpr uint32_t MDF_VOL = 0x3;
constexpr uint32_t MDF_ATTRDEF = 0x4;
constexpr uint32_t MDF_ROOT = 0x5;
constexpr uint32_t MDF_BITMAP = 0x6;
constexpr uint32_t MDF_BOOT = 0x7;
constexpr uint32_t MDF_BADCL = 0x8;
constexpr uint32_t MDF_SECURE = 0x9;
constexpr uint32_t MDF_UPCASE = 0xA;
constexpr uint32_t MDF_EXTEND = 0xB;

/* Attribute data structure */

// Resident attribute (follows the common header)
NTFS_STRUCT_BEGIN(ResidentData) {
    uint32_t size;
    uint16_t offset;
    uint8_t indexed_flag;
    uint8_t padding;
} NTFS_STRUCT_END(ResidentData)
static_assert(sizeof(ResidentData) == 8, "ResidentData must be 8 bytes");

// Non-resident attribute (follows the common header)
NTFS_STRUCT_BEGIN(NonResidentData) {
    uint64_t VCN_start;             // Virtual Cluster Number
    uint64_t VCN_end;
    uint16_t offset;                // Offset to the runlist
    uint16_t compr_unit_size;
    uint32_t unused;
    uint64_t alloc_size;
    uint64_t actual_size;
    uint64_t init_size;
} NTFS_STRUCT_END(NonResidentData)
static_assert(sizeof(NonResidentData) == 48, "NonResidentData must be 48 bytes");

NTFS_STRUCT_BEGIN(MFTAttrHeader) {
    uint32_t type;
    uint32_t length;
    uint8_t resident_flag;
    uint8_t name_length;            // In UTF-16 characters
    uint16_t name_off;
    uint16_t flags;
    uint16_t attr_id;
} NTFS_STRUCT_END(MFTAttrHeader)
static_assert(sizeof(MFTAttrHeader) == 16, "MFTAttrHeader must be 16 bytes");

// Flags
constexpr uint32_t ATTR_RESIDENT = 0x00;
constexpr uint32_t ATTR_NONRESIDENT = 0x01;

constexpr uint32_t ATTR_COMPRESSED = 0x0001;
constexpr uint32_t ATTR_ENCRYPTED = 0x4000;
constexpr uint32_t ATTR_SPARSE = 0x8000;

constexpr uint32_t END_OF_ENTRY = 0xFFFFFFFF;

// Basic MFT Attributes

constexpr uint32_t ATTR_STDINF = 0x10;
constexpr uint32_t ATTR_ATTR_LIST = 0x20;
constexpr uint32_t ATTR_FILENAME = 0x30;
constexpr uint32_t ATTR_OBJECTID = 0x40;
constexpr uint32_t ATTR_SECURITY_DESC = 0x50;
constexpr uint32_t ATTR_VOLUME_NAME = 0x60;
constexpr uint32_t ATTR_VOLUME_INFO = 0x70;
constexpr uint32_t ATTR_DATA = 0x80;
constexpr uint32_t ATTR_INDEX_ROOT = 0x90;
constexpr uint32_t ATTR_INDEX_ALLOCATION = 0xA0;
constexpr uint32_t ATTR_BITMAP = 0xB0;
constexpr uint32_t ATTR_REPARSE_POINT = 0xC0;
constexpr uint32_t ATTR_EA_INFORMATION = 0xD0; // Extended attributes information
constexpr uint32_t ATTR_EA = 0xE0; // Extended attributes
constexpr uint32_t ATTR_PROPERTY_SET = 0xF0;
constexpr uint32_t ATTR_LOGGED_UTILITY_STREAM = 0x100;

/* Index data structures */

// Node header (common to $INDEX_ROOT and INDX records). Offsets are relative
// to the start of this header.
NTFS_STRUCT_BEGIN(IdxNodeHead) {
    uint32_t start_off;
    uint32_t end_used_off;
    uint32_t end_alloc_off;
    uint32_t flags;
} NTFS_STRUCT_END(IdxNodeHead)
static_assert(sizeof(IdxNodeHead) == 16, "IdxNodeHead must be 16 bytes");

// Flags
constexpr uint32_t IDX_NODE_CHILD = 0x00000001;

// $INDEX_ROOT attribute header
NTFS_STRUCT_BEGIN(IdxRootHead) {
    uint32_t type;                  // Attribute type being indexed (0x30 for directories, 0 for views)
    uint32_t collation_rule;
    uint32_t size_bytes;            // Size of each index record
    uint8_t size_clusters;          // Same encoding as BootSector::index_size
    uint8_t unused[3];
} NTFS_STRUCT_END(IdxRootHead)
static_assert(sizeof(IdxRootHead) == 16, "IdxRootHead must be 16 bytes");

// Index Record header (INDX), followed by an IdxNodeHead at offset 0x18
NTFS_STRUCT_BEGIN(IdxRecordHead) {
    uint32_t signature;
    uint16_t fixup_off;
    uint16_t fixup_entries;
    uint64_t LSN;
    uint64_t VCN;
} NTFS_STRUCT_END(IdxRecordHead)
static_assert(sizeof(IdxRecordHead) == 24, "IdxRecordHead must be 24 bytes");

constexpr uint32_t NTFS_IDXREC_MAGIC = 0x58444e49; // "INDX"

// Generic index entry header.
// For directory ($I30) entries the first 8 bytes are an MFT reference.
// For view indexes ($SDH, $SII, $O, $Q, $R) they are:
//   uint16 data_offset, uint16 data_length, uint32 reserved
NTFS_STRUCT_BEGIN(IdxEntryHead) {
    uint8_t file_ref[6];
    uint16_t file_seq;
    uint16_t length_entry;
    uint16_t length_stream;         // Length of the key (e.g. the $FILE_NAME attribute)
    uint32_t flags;
} NTFS_STRUCT_END(IdxEntryHead)
static_assert(sizeof(IdxEntryHead) == 16, "IdxEntryHead must be 16 bytes");

constexpr uint32_t IDX_SUBNODE = 0x00000001;
constexpr uint32_t IDX_LAST = 0x00000002;

/* Attributes */

// $FILE_NAME
NTFS_STRUCT_BEGIN(FileNameAttr) {
    uint8_t parent_reference[6];
    uint16_t seq_number;
    uint64_t creation_time;
    uint64_t modified_time;
    uint64_t mft_modified_time;
    uint64_t accessed_time;
    uint64_t alloc_size;
    uint64_t real_size;
    uint32_t flags;
    uint32_t reparse_value;
    uint8_t name_length;
    uint8_t name_space;
} NTFS_STRUCT_END(FileNameAttr)
static_assert(sizeof(FileNameAttr) == 66, "FileNameAttr must be 66 bytes");

constexpr uint32_t NAMESPACE_POSIX = 0x00;
constexpr uint32_t NAMESPACE_WIN32 = 0x01;
constexpr uint32_t NAMESPACE_DOS = 0x02;
constexpr uint32_t NAMESPACE_WIN_DOS = 0x03;

// $STANDARD_INFORMATION (only the first 48 bytes exist on NTFS 1.x volumes)
NTFS_STRUCT_BEGIN(StandardInfoAttr) {
    uint64_t creation_time;
    uint64_t modified_time;
    uint64_t mft_modified_time;
    uint64_t accessed_time;
    uint32_t dos_perms;
    uint32_t max_version;
    uint32_t version;
    uint32_t class_id;
    uint32_t owner_id;
    uint32_t security_id;
    uint64_t quota_charged;
    uint64_t usn;
} NTFS_STRUCT_END(StandardInfoAttr)
static_assert(sizeof(StandardInfoAttr) == 72, "StandardInfoAttr must be 72 bytes");

// Flags
constexpr uint32_t STDINF_READONLY = 0x00000001;
constexpr uint32_t STDINF_HIDDEN = 0x00000002;
constexpr uint32_t STDINF_SYSTEM = 0x00000004;
constexpr uint32_t STDINF_ARCHIVE = 0x00000020;
constexpr uint32_t STDINF_DEVICE = 0x00000040;
constexpr uint32_t STDINF_NORMAL = 0x00000080;
constexpr uint32_t STDINF_TEMPORARY = 0x00000100;
constexpr uint32_t STDINF_SPARSE_FILE = 0x00000200;
constexpr uint32_t STDINF_REPARSE_POINT = 0x00000400;
constexpr uint32_t STDINF_COMPRESSED = 0x00000800;
constexpr uint32_t STDINF_OFFLINE = 0x00001000;
constexpr uint32_t STDINF_NOT_CONTENT_INDEXED = 0x00002000;
constexpr uint32_t STDINF_ENCRYPTED = 0x00004000;

// $VOLUME_NAME just has name (UTF-16 Unicode)

// $VOLUME_INFORMATION
NTFS_STRUCT_BEGIN(VolumeInfoAttr) {
    uint64_t unused;
    uint8_t max_version;            // Major version
    uint8_t min_version;            // Minor version
    uint16_t flags;
} NTFS_STRUCT_END(VolumeInfoAttr)
static_assert(sizeof(VolumeInfoAttr) == 12, "VolumeInfoAttr must be 12 bytes");

// Flags
constexpr uint32_t VOL_DIRTY = 0x0001;
constexpr uint32_t VOL_RESIZE_LOG = 0x0002;
constexpr uint32_t VOL_UPGRADE_MOUNT = 0x0004;
constexpr uint32_t VOL_MOUNT_NT = 0x0008;
constexpr uint32_t VOL_DELETE_USN = 0x0010;
constexpr uint32_t VOL_REPAIR = 0x0020;
constexpr uint32_t VOL_MOD_CHKDSK = 0x8000;

// $ATTRIBUTE_LIST entry
NTFS_STRUCT_BEGIN(AttrListAttr) {
    uint32_t type;
    uint16_t length;
    uint8_t name_length;
    uint8_t name_off;
    uint64_t VCN;
    uint8_t file_reference[6];
    uint16_t seq_number;
    uint16_t id;
} NTFS_STRUCT_END(AttrListAttr)
static_assert(sizeof(AttrListAttr) == 26, "AttrListAttr must be 26 bytes");

// $OBJECT_ID
NTFS_STRUCT_BEGIN(ObjectIdAttr) {
    uint64_t object_id[2];
    uint64_t birth_volume_id[2];
    uint64_t birth_object_id[2];
    uint64_t birth_domain_id[2];
} NTFS_STRUCT_END(ObjectIdAttr)

// $REPARSE_POINT
NTFS_STRUCT_BEGIN(ReparsePointAttr) {
    uint32_t flags;                 // Reparse tag
    uint16_t size;
    uint16_t unused;
    uint16_t target_name_offset;
    uint16_t target_name_length;
    uint16_t print_target_name_offset;
    uint16_t print_target_name_length;
} NTFS_STRUCT_END(ReparsePointAttr)

// $BITMAP is just a bitmap

/* Important files */

// $AttrDef
NTFS_STRUCT_BEGIN(AttrDefAttr) {
    uint16_t name[64];              // UTF-16, zero padded
    uint32_t type;
    uint32_t display_rule;
    uint32_t collation_rule;
    uint32_t flags;
    uint64_t min_size;
    uint64_t max_size;
} NTFS_STRUCT_END(AttrDefAttr)
static_assert(sizeof(AttrDefAttr) == 160, "AttrDefAttr must be 160 bytes");

// Flags
constexpr uint32_t ATTRDEF_INDEX = 0x00000002;
constexpr uint32_t ATTRDEF_RESIDENT = 0x00000040;
constexpr uint32_t ATTRDEF_NONRESIDENT = 0x00000080;

// $Secure: $SDS stream entry header
NTFS_STRUCT_BEGIN(SDSEntryHead) {
    uint32_t hash;
    uint32_t sec_id;
    uint64_t offset;
    uint32_t size;
} NTFS_STRUCT_END(SDSEntryHead)

// $Secure:$SII key / $SDH key
NTFS_STRUCT_BEGIN(SIIKey) {
    uint32_t sec_id;
} NTFS_STRUCT_END(SIIKey)

NTFS_STRUCT_BEGIN(SDHKey) {
    uint32_t hash;
    uint32_t sec_id;
} NTFS_STRUCT_END(SDHKey)

NTFS_STRUCT_BEGIN(SecurityDescHead) {
    uint8_t revision;
    uint8_t padding;
    uint16_t control;
    uint32_t owner_offset;
    uint32_t group_offset;
    uint32_t sacl_offset;
    uint32_t dacl_offset;
} NTFS_STRUCT_END(SecurityDescHead)

NTFS_STRUCT_BEGIN(ACLHead) {
    uint8_t revision;
    uint8_t padding;
    uint16_t size;      // Header included
    uint16_t ace_count;
    uint16_t padding2;
} NTFS_STRUCT_END(ACLHead)

NTFS_STRUCT_BEGIN(ACEHead) {
    uint8_t type;
    uint8_t flags;
    uint16_t size;      // Header included
} NTFS_STRUCT_END(ACEHead)

NTFS_STRUCT_BEGIN(SIDHead) {
    uint8_t revision;
    uint8_t sub_authority_count;
    uint8_t authority[6];           // Big-endian
} NTFS_STRUCT_END(SIDHead)

// Security descriptor control
constexpr uint16_t SD_DACL_PRESENT = 0x0004;
constexpr uint16_t SD_SACL_PRESENT = 0x0010;

// ACE types
constexpr uint8_t ACE_ALLOWED = 0x00;
constexpr uint8_t ACE_DENIED = 0x01;
constexpr uint8_t ACE_AUDIT = 0x02;
constexpr uint8_t ACE_ALARM = 0x03;
constexpr uint8_t ACE_ALLOWED_OBJECT = 0x05;
constexpr uint8_t ACE_DENIED_OBJECT = 0x06;
constexpr uint8_t ACE_AUDIT_OBJECT = 0x07;
constexpr uint8_t ACE_ALARM_OBJECT = 0x08;
constexpr uint8_t ACE_ALLOWED_CALLBACK = 0x09;
constexpr uint8_t ACE_DENIED_CALLBACK = 0x0A;
constexpr uint8_t ACE_AUDIT_CALLBACK = 0x0D;
constexpr uint8_t ACE_ALARM_CALLBACK = 0x0E;
constexpr uint8_t ACE_MANDATORY_LABEL = 0x11;
constexpr uint8_t ACE_RESOURCE_ATTRIBUTE = 0x12;
constexpr uint8_t ACE_SCOPED_POLICY = 0x13;

/***** UsnJrnl *****/

NTFS_STRUCT_BEGIN(UsnMax) {
    uint64_t max_size;
    uint64_t alloc_delta;
    uint64_t usn_journal_id;
    uint64_t lowest_valid_usn;
} NTFS_STRUCT_END(UsnMax)
static_assert(sizeof(UsnMax) == 32, "UsnMax must be 32 bytes");

NTFS_STRUCT_BEGIN(UsnRecordHead) {
    uint32_t length;
    uint16_t major_version;
    uint16_t minor_version;
    uint8_t file_ref[6];
    uint16_t file_seq;
    uint8_t parent_ref[6];
    uint16_t parent_seq;
    uint64_t usn;               // Offset of record in $J
    uint64_t timestamp;
    uint32_t reason;
    uint32_t source_info;
    uint32_t security_id;
    uint32_t file_attributes;
    uint16_t name_length;
    uint16_t name_offset;
} NTFS_STRUCT_END(UsnRecordHead)
static_assert(sizeof(UsnRecordHead) == 60, "UsnRecordHead must be 60 bytes");

constexpr uint64_t USN_PAGE_SIZE = 4096;    // A record never crosses a page
constexpr uint64_t USN_MAX_RECORD = 576;    // Header + 255 UTF-16 characters, aligned to 8

/**** Complete data structures for NTFS ****/

struct MFTAttr {
    MFTAttrHeader header{};
    uint32_t offset = 0;            // Offset from beginning of the MFT entry
    union {
        ResidentData resident_attr;
        NonResidentData non_resident_attr;
    } content{};
    std::string name;               // Attribute name (e.g. "$I30"), UTF-8
};

struct MFTEntry {
    MFTEntryHeader header{};
    std::vector<MFTAttr> attrs;
    std::vector<uint8_t> raw;       // Full record with fixups applied
    uint64_t free_space = 0;
    uint64_t number = 0;
    bool valid = false;             // Signature "FILE" found and record parsed
    bool fixup_ok = false;          // Every sector carried the expected update sequence number
};

struct DataRun {
    int64_t cluster_offset = 0;     // Absolute LCN where the run starts (0 if sparse)
    uint64_t cluster_count = 0;
    bool is_sparse = false;
    uint64_t vcn_start = 0;         // First VCN covered by this run
};

struct DataAttr {
    bool is_resident = true;
    std::vector<uint8_t> resident_data;
    uint64_t logical_size = 0;      // Actual size of the stream
    uint64_t init_size = 0;         // Bytes past this point read as zero
    uint64_t alloc_size = 0;
    std::vector<DataRun> runs;
};

struct AttrDefEntry {
    std::string name;
    uint32_t flags = 0;
    uint64_t min_size = 0;
    uint64_t max_size = 0;
};

// B-Tree nodes
struct IdxNode;

struct IdxEntry {
    IdxEntryHead head{};
    std::vector<uint8_t> content;   // Key stream (e.g. $FILE_NAME for directories)
    std::vector<uint8_t> data;      // Data part (view indexes only)
    uint64_t child_vcn = 0;
    std::shared_ptr<IdxNode> child;
};

struct IdxNode {
    IdxNodeHead head{};
    std::vector<IdxEntry> entries;
    bool is_root = false;
    uint64_t vcn = 0;               // VCN of the INDX record holding this node
    uint64_t record_offset = 0;     // Byte offset of the record inside $INDEX_ALLOCATION
    std::string error;              // Non-empty when the record could not be read/validated
};

struct IdxRecord {
    IdxRecordHead head{};
    IdxNode node;
};

struct IdxRoot {
    IdxRootHead head{};
    IdxNode node;                   // Always has just one node (root)
    std::string name;
    uint32_t record_size = 0;
    bool found = false;
};

struct Sid { 
    uint8_t revision = 0; 
    uint64_t authority = 0; 
    std::vector<uint32_t> sub_authorities; 
};

struct Ace { 
    uint8_t type = 0; 
    uint8_t flags = 0; 
    uint32_t mask = 0; 
    Sid sid; 
};

struct SecurityDescriptor {
    uint16_t control = 0;
    std::optional<Sid> owner, group;
    std::optional<std::vector<Ace>> sacl, dacl;
};
struct UsnRecord {
    UsnRecordHead head{};
    std::string name;
    uint64_t offset = 0;
};

struct NTFSImage {
    BootSector boot_sector_info{};
    uint32_t entry_size = 0;
    uint32_t index_record_size = 0;
    uint64_t cluster_size = 0;
    uint64_t total_clusters = 0;
    VolumeInfoAttr volume_info{};
    std::string volume_name;
    std::unordered_map<uint32_t, AttrDefEntry> attribute_definitions;

    // Cached streams used constantly while browsing
    bool mft_loaded = false;
    DataAttr mft_data;              // $MFT:$DATA (the MFT may be fragmented)
    DataAttr mft_bitmap;            // $MFT:$BITMAP (allocated entries)
    DataAttr volume_bitmap;         // $Bitmap:$DATA (allocated clusters)
    std::unordered_map<uint32_t, SDSEntryHead> security_tree;
    DataAttr security_descriptors;  // $Secure:$DATA:$SDS (all security descriptors)
    uint64_t usn_journal_entry = 0; // MFT entry of $Extend/$UsnJrnl (0: no journal)
    DataAttr j_usnjrnl;             // $Extend:$DATA:$J (entries)
    UsnMax usn_max{};               // $Extend:$DATA:$Max
    std::vector<DataRun> bad_cluster_runs; // $BadClus:$Bad non-sparse runs
};

/* End of file */

} // namespace ntfs
