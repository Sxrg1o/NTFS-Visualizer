from dataclasses import dataclass, field
from typing import List, Union, Optional
from enum import IntEnum

@dataclass
class BootSectorField:
    description: str
    value: str | int | bytes
    offset: int
    size: int

@dataclass
class BootSectorInfo:
    fields: List[BootSectorField]
    raw_bytes: bytes

class ClusterStatus(IntEnum):
    FREE = 0
    USED = 1
    BAD = 2

@dataclass
class DataAreaInfo:
    total_clusters: int
    cluster_size_bytes: int
    total_size_bytes: int
    clusters_per_page: int

@dataclass
class ClusterChunk:
    start_cluster_index: int
    statuses: List[ClusterStatus]
    used_clusters: int
    free_clusters: int
    bad_clusters: int

@dataclass
class AttributeSummary:
    type_name: str
    type_code: int
    attr_id: int
    is_non_resident: bool
    length: int
    name_length: int
    flags: int
    custom_name: str = ""

@dataclass
class MFTEntry:
    entry_number: int
    file_name: str
    permissions: str
    attributes: List[AttributeSummary] = field(default_factory=list)

@dataclass
class StandardInfoAttr:
    creation_time: int
    modified_time: int
    mft_modified_time: int
    accessed_time: int
    dos_perms: int
    max_version: int
    version: int
    security_id: int
    owner_id: int

@dataclass
class FileNameAttr:
    parent_reference: int
    creation_time: int
    modified_time: int
    mft_modified_time: int
    accessed_time: int
    alloc_size: int
    real_size: int
    flags: int
    name_length: int

@dataclass
class DataRunDetail:
    cluster_offset: int
    cluster_count: int
    is_sparse: bool

@dataclass
class AttributeListEntryDetail:
    type_name: str
    mft_reference: int
    id: int

@dataclass
class AttributeHeader:
    type: int
    length: int
    resident_flag: int
    name_length: int
    name_off: int
    flags: int
    attr_id: int

@dataclass
class EntryHeader:
    signature: int
    alloc_size: int
    used_size: int
    flags: int
    first_attr_off: int

@dataclass
class AttributeLayoutDetail:
    header: AttributeHeader
    name: str
    custom_name: str
    special_data: Optional[Union[List[DataRunDetail], List[AttributeListEntryDetail]]]

@dataclass
class MFTEntryLayoutDetail:
    header: EntryHeader
    attributes: List[AttributeLayoutDetail]
    free_space_size: int

@dataclass
class UnparsedAttribute:
    raw_bytes: bytes

@dataclass
class AttributeDetail:
    summary: AttributeSummary
    attr: Union[StandardInfoAttr, FileNameAttr, UnparsedAttribute]

@dataclass
class IndexTreeDisplayNode:
    type_name: str  # 'ROOT', 'NODE', 'ENTRY'
    display_text: str
    details: dict
    parent: Optional['IndexTreeDisplayNode'] = None
    children: List['IndexTreeDisplayNode'] = field(default_factory=list)
