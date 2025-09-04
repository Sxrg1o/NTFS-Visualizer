from typing import Tuple

class FileSystemContext:
    ...

class BootSector:
    jump_instruction: Tuple[int, int, int]
    unused1: bytes
    unused2: bytes
    unused3: bytes
    unused4: bytes
    boot_code: bytes
    oem_name: int
    bytes_x_sector: int
    sectors_x_cluster: int
    reserved_sectors: int
    media_descriptor: int
    sectors_x_volume: int
    cluster_MFT_start: int
    cluster_MFTMirr_start: int
    entry_size: int
    index_size: int
    serial_number: int
    unused5: int
    signature: int

def create_context(file_path: str, is_partition: bool) -> FileSystemContext: ...

def verify_filesystem(context: FileSystemContext, expected_fs: str) -> bool: ...

def ntfs_initialize(context: FileSystemContext) -> bool: ...

def ntfs_get_boot_sector(context: FileSystemContext) -> BootSector: ...

def ntfs_get_boot_sector_raw_bytes(context: FileSystemContext) -> bytes: ...
