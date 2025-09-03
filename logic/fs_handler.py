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
