from abc import ABC, abstractmethod

class FileSystemHandlerBase(ABC):
    def __init__(self, context):
        self.context = context

    @abstractmethod
    def get_structured_boot_record_data(self):
        pass

    @abstractmethod
    def get_raw_boot_record_hexdump(self):
        pass

    @abstractmethod
    def get_volume_statistics(self) -> dict:
        pass

    @abstractmethod
    def get_cluster_statuses(self, start_cluster: int, count: int) -> list:
        pass

    @abstractmethod
    def get_raw_cluster_bytes(self, cluster_number: int) -> bytes:
        pass

    @abstractmethod
    def get_mft_entry_details(self, start_entry: int, count: int) -> dict:
        pass
