from typing import List, Optional, Tuple, Union
import enum

class FSType(enum.Enum):
    FS_NTFS = 0
    FS_UNKNOWN = 1

class FileSystemContext:
    """Represents the context for filesystem operations."""
    pass

def create_context(file_path: str, read_only: bool) -> Optional[FileSystemContext]:
    """
    Create a filesystem context from an image path.

    Args:
        file_path: Path to the filesystem image
        read_only: Whether to open in read-only mode

    Returns:
        FileSystemContext or None if creation failed
    """
    ...

def verify_filesystem(context: FileSystemContext, fs_type: str) -> bool:
    """
    Verify if the image corresponds to the expected filesystem type.

    Args:
        context: The filesystem context
        fs_type: Expected filesystem type (e.g., "NTFS")

    Returns:
        True if the filesystem matches the expected type
    """
    ...

# NTFS-specific bindings

class BootSector:
    """NTFS boot sector structure."""
    jump_instruction: Tuple[int, int, int]
    oem_name: int
    bytes_x_sector: int
    sectors_x_cluster: int
    reserved_sectors: int
    unused1: bytes
    media_descriptor: int
    unused2: bytes
    sectors_x_volume: int
    cluster_MFT_start: int
    cluster_MFTMirr_start: int
    entry_size: int
    unused3: bytes
    index_size: int
    unused4: bytes
    serial_number: int
    unused5: int
    boot_code: bytes
    signature: int

def ntfs_initialize(context: FileSystemContext) -> bool:
    """
    Initialize the NTFS boot sector and read AttrDef and VolumeInfo.

    Args:
        context: The filesystem context

    Returns:
        True if initialization was successful
    """
    ...

def ntfs_get_boot_sector(context: FileSystemContext) -> BootSector:
    """
    Return the parsed BootSector structure.

    Args:
        context: The filesystem context

    Returns:
        The parsed boot sector
    """
    ...

def ntfs_get_boot_sector_raw_bytes(context: FileSystemContext) -> bytes:
    """
    Return the raw bytes of the boot sector.

    Args:
        context: The filesystem context

    Returns:
        Raw bytes of the boot sector
    """
    ...

class ClusterStatusType(enum.Enum):
    FREE = 0
    USED = 1
    BAD = 2

class ClusterStatus:
    """Represents the status of a cluster chunk."""
    clusters: List[int]

def ntfs_get_cluster_status_chunk(context: FileSystemContext, chunk_index: int) -> ClusterStatus:
    """
    Return the status (free, used, bad) of a block of clusters.

    Args:
        context: The filesystem context
        chunk_index: Index of the cluster chunk

    Returns:
        Status information for the cluster chunk
    """
    ...

def ntfs_get_cluster_raw_bytes(context: FileSystemContext, cluster_number: int) -> bytes:
    """
    Return the raw bytes of a specific cluster.

    Args:
        context: The filesystem context
        cluster_number: Cluster number to read

    Returns:
        Raw bytes of the specified cluster
    """
    ...

class MFTEntryHeader:
    """Header of an MFT entry."""
    signature: int
    flags: int
    used_size: int
    alloc_size: int
    first_attr_off: int

class MFTAttrHeader:
    """Header of an MFT attribute."""
    type: int
    length: int
    resident_flag: int
    attr_id: int
    name_length: int

class MFTAttr:
    """Represents an MFT attribute."""
    header: MFTAttrHeader

class MFTEntry:
    """Represents an MFT entry."""
    header: MFTEntryHeader
    number: int
    attrs: List[MFTAttr]
    free_space: int

class DataRun:
    """Represents a data run in an attribute."""
    cluster_offset: int
    cluster_count: int
    is_sparse: bool

class AttributeListEntry:
    """Entry in an attribute list."""
    type: int
    mft_reference: int
    id: int
    name: str

class SpecialDataType(enum.Enum):
    """Types of special data in attributes."""
    NONE = 0
    DATA_RUNS = 1
    ATTR_LIST = 2

class AttributeLayout:
    """Layout information for an attribute."""
    header: MFTAttrHeader
    name: str
    custom_name: str
    type: SpecialDataType
    data_runs: List[DataRun]
    attribute_list: List[AttributeListEntry]

class MFTEntryLayout:
    """Layout information for an MFT entry."""
    header: MFTEntryHeader
    attributes: List[AttributeLayout]
    free_space_size: int

class AttributeSummary:
    """Summary information for an attribute."""
    type_code: int
    attr_id: int
    is_non_resident: bool
    type_name: str
    length: int
    name_length: int
    flags: int
    custom_name: str
    data_size: int

class MFTEntrySummary:
    """Summary information for an MFT entry."""
    entry_number: int
    file_name: str
    permissions_string: str
    data_size: int
    attributes: List[AttributeSummary]

def ntfs_get_mft_summary_paginated(context: FileSystemContext, start: int, count: int) -> Tuple[List[MFTEntrySummary], int]:
    """
    Get a list of MFT entry summaries.

    Args:
        context: The filesystem context
        start: Starting MFT entry number
        count: Number of entries to retrieve

    Returns:
        Tuple of (list of entry summaries, number of slots checked)
    """
    ...

def ntfs_get_mft_entry_layout(context: FileSystemContext, entry_num: int) -> MFTEntryLayout:
    """
    Return a detailed structural 'map' of an MFT entry.

    Args:
        context: The filesystem context
        entry_num: MFT entry number

    Returns:
        Layout information for the specified entry
    """
    ...

def ntfs_get_raw_attribute_bytes(context: FileSystemContext, entry_number: int, attr_type: int, attr_id: int, offset: int, length: int) -> bytes:
    """
    Decode and return a chunk of the content of an attribute as bytes.
    Args:
        context: The filesystem context
        entry_number: MFT entry number
        attr_type: Attribute type code
        attr_id: Attribute ID
        offset: Start byte offset
        length: Number of bytes to read
    Returns:
        Raw content of the attribute chunk as bytes
    """
    ...

class IdxRootHead:
    """Header of an index root."""
    type: int
    collation_rule: int

class IdxNodeHead:
    """Header of an index node."""
    start_off: int
    flags: str

class IdxEntryHead:
    """Header of an index entry."""
    length_stream: int
    length_entry: int
    flags: str
    file_ref: bytes

class IdxEntry:
    """Represents an entry in an index."""
    head: IdxEntryHead
    content: List[int]
    child: 'IdxNode'

class IdxNode:
    """Represents a node in an index tree."""
    head: IdxNodeHead
    entries: List[IdxEntry]

class IdxRoot:
    """Represents the root of an index tree."""
    head: IdxRootHead
    node: IdxNode
    name: str

def ntfs_get_index_tree(context: FileSystemContext, entry_number: int, name: str) -> Optional[IdxRoot]:
    """
    Parse and return the B-Tree of an index (e.g., '$I30') for an MFT entry.

    Args:
        context: The filesystem context
        entry_number: MFT entry number
        name: Index name (e.g., "$I30")

    Returns:
        The index tree root or None if not found
    """
    ...

def ntfs_get_filename_from_content(buffer: bytes) -> str:
    """
    Extract a filename from the content buffer of an IdxEntry.

    Args:
        buffer: Content bytes

    Returns:
        Extracted filename
    """
    ...

class AttributeField:
    """Field in an attribute."""
    name: str
    value: Union[str, int]
    offset: int
    size: int
    description: str

def ntfs_parse_standard_info(context: FileSystemContext, entry_number: int, attr_type: int, attr_id: int) -> List[AttributeField]:
    """
    Parse the content of a $STANDARD_INFORMATION attribute.

    Args:
        context: The filesystem context
        entry_number: MFT entry number
        attr_type: Attribute type code
        attr_id: Attribute ID

    Returns:
        List of parsed attribute fields
    """
    ...

def ntfs_parse_file_name(context: FileSystemContext, entry_number: int, attr_type: int, attr_id: int) -> List[AttributeField]:
    """
    Parse the content of a $FILE_NAME attribute.

    Args:
        context: The filesystem context
        entry_number: MFT entry number
        attr_type: Attribute type code
        attr_id: Attribute ID

    Returns:
        List of parsed attribute fields
    """
    ...
