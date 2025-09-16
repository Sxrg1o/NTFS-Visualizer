from PyQt6.QtCore import QObject, pyqtSignal
from logic.ntfs.models import MFTEntry, DataDetail, MFTEntryLayoutDetail, IndexTreeDisplayNode

class AppSignals(QObject):
    mft_entry_selected = pyqtSignal(MFTEntry)
    mft_selection_cleared = pyqtSignal()

    view_mft_data_hex_requested = pyqtSignal(MFTEntry, DataDetail)
    view_mft_attribute_detail_requested = pyqtSignal(MFTEntry, object)
    view_entry_structure_requested = pyqtSignal(MFTEntry, MFTEntryLayoutDetail)
    view_index_tree_requested = pyqtSignal(MFTEntry, IndexTreeDisplayNode)

    return_to_mft_main_view = pyqtSignal()

app_signals = AppSignals()
