from dataclasses import dataclass, field
from typing import List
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

@dataclass
class Attribute:
    type_name: str
    type_code: int
    attr_id: int
    is_not_resident: bool

@dataclass
class MFTEntry:
    entry_number: int
    file_name: str
    permissions: str
    attributes: List[Attribute] = field(default_factory=list)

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
