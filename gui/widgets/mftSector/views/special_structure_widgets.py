from PyQt6.QtWidgets import QWidget, QVBoxLayout, QPushButton, QLabel, QFrame, QFormLayout, QTableWidgetItem, QTableWidget, QHeaderView
from PyQt6.QtCore import Qt, pyqtSignal
from PyQt6.QtGui import QCursor
from logic.ntfs.models import AttributeLayoutDetail, DataRunDetail, AttributeListEntryDetail

class CollapsibleBlock(QFrame):
    hover_signal = pyqtSignal(bool, str)

    def __init__(self, identifier: str, parent=None):
        super().__init__(parent)
        self.identifier = identifier
        self.is_collapsible = True

        self.main_layout = QVBoxLayout(self)
        self.main_layout.setContentsMargins(0, 0, 0, 0)
        self.main_layout.setSpacing(0)

        self.header_btn = QPushButton()
        self.header_btn.setCheckable(True)
        self.header_btn.setChecked(True)
        self.header_btn.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.header_btn.setStyleSheet("text-align: left; padding: 10px;")

        self.content_frame = QFrame()
        self.content_layout = QFormLayout(self.content_frame)
        self.content_layout.setContentsMargins(15, 10, 15, 10)
        self.content_layout.setSpacing(8)
        self.content_layout.setLabelAlignment(Qt.AlignmentFlag.AlignLeft)
        self.content_layout.setFieldGrowthPolicy(QFormLayout.FieldGrowthPolicy.AllNonFixedFieldsGrow)
        self.content_frame.setStyleSheet("background-color: transparent; border-top: 1px solid #3c3c3c;")

        self.main_layout.addWidget(self.header_btn)
        self.main_layout.addWidget(self.content_frame)

        self.header_btn.toggled.connect(self.toggle_content)

        self.setMouseTracking(True)
        self.header_btn.setMouseTracking(True)

    def set_header_text(self, title: str, size: int):
        icon = "▼" if self.header_btn.isChecked() else "►"
        self.header_btn.setText(f"{icon} {title} ({size} bytes)")

    def toggle_content(self, checked):
        self.content_frame.setVisible(checked)
        current_text = self.header_btn.text().split(" ", 1)[1]
        icon = "▼" if checked else "►"
        self.header_btn.setText(f"{icon} {current_text}")

    def add_detail_row(self, label: str, value: str):
        label_widget = QLabel(label)
        value_widget = QLabel(str(value))
        value_widget.setWordWrap(True)
        value_widget.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.content_layout.addRow(label_widget, value_widget)

    def enterEvent(self, event):
        self.hover_signal.emit(True, self.identifier)
        super().enterEvent(event)

    def leaveEvent(self, a0):
        self.hover_signal.emit(False, self.identifier)
        super().leaveEvent(a0)

class MFTHeaderWidget(CollapsibleBlock):
    def __init__(self, header_data: object, parent=None):
        super().__init__("header", parent)
        self.setObjectName("MFTHeaderBlock")
        size = getattr(header_data, 'bytes_used', 0)
        self.set_header_text("File Record Header", size)

        self.add_detail_row("Signature:", getattr(header_data, 'signature', 'N/A'))
        self.add_detail_row("Sequence:", str(getattr(header_data, 'sequence', 'N/A')))
        self.add_detail_row("Link Count:", str(getattr(header_data, 'link_count', 'N/A')))
        self.add_detail_row("First Attr Offset:", str(getattr(header_data, 'attr_offset', 'N/A')))

class AttributeLayoutWidget(CollapsibleBlock):
    def __init__(self, attr_layout: AttributeLayoutDetail, parent=None):
        attr_id = f"attr_{attr_layout.header.attr_id}"
        super().__init__(attr_id, parent)

        is_resident = not attr_layout.header.resident_flag
        attr_type = attr_layout.name
        attr_size = attr_layout.header.length

        self.setToolTip(f"Tipo de Atributo: {attr_type}")

        is_non_resident_data = "DATA" in attr_type.upper() and not is_resident

        self.setObjectName("ResidentAttributeBlock" if is_resident else "NonResidentAttributeBlock")
        residency_text = "Resident" if is_resident else "Non-resident"
        self.set_header_text(f"{attr_type} ({residency_text})", attr_size)

        header_details = attr_layout.header
        self.add_detail_row("Type Code:", hex(getattr(header_details, 'type', 0)))
        self.add_detail_row("Length:", str(getattr(header_details, 'length', 'N/A')))
        self.add_detail_row("Is Resident:", str(not getattr(header_details, 'resident_flag', True)))
        self.add_detail_row("Attribute ID:", str(getattr(header_details, 'attr_id', 'N/A')))
        self.add_detail_row("Name Length:", str(getattr(header_details, 'name_length', 'N/A')))

        if is_non_resident_data:
            self.setup_non_resident_data_view(attr_layout)
        elif attr_layout.special_data:
            for i, item in enumerate(attr_layout.special_data):
                if isinstance(item, DataRunDetail):
                    self.add_detail_row(f"Run {i+1} Offset:", str(item.cluster_offset))
                    self.add_detail_row(f"Run {i+1} Count:", str(item.cluster_count))
                    self.add_detail_row(f"Run {i+1} Sparse:", str(item.is_sparse))
                elif isinstance(item, AttributeListEntryDetail):
                    self.add_detail_row(f"List Entry {i+1} Name:", item.type_name)
                    self.add_detail_row(f"List Entry {i+1} MFT Ref:", str(item.mft_reference))
                else:
                    self.add_detail_row(f"Data {i+1}:", str(item))
        else:
            self.add_detail_row("Content:", "Resident data stored within attribute header.")


    def setup_non_resident_data_view(self, attr_layout: AttributeLayoutDetail):
        while self.content_layout.count():
            base_content = self.content_layout.takeAt(0)
            if base_content:
                widget = base_content.widget()
                if widget:
                    widget.deleteLater()

        clusters_data = attr_layout.special_data if attr_layout.special_data else []

        self.cta_button = QPushButton(f"Ver Mapeo de Clusters ({len(clusters_data)} fragmentos)")
        self.cta_button.setObjectName("ctaButton")
        self.cta_button.setCheckable(True)
        self.cta_button.setCursor(Qt.CursorShape.PointingHandCursor)
        self.content_layout.addWidget(self.cta_button)

        self.mapping_panel = ClusterMappingWidget(clusters_data)
        self.mapping_panel.setVisible(False)
        self.content_layout.addWidget(self.mapping_panel)

        self.cta_button.toggled.connect(self.mapping_panel.setVisible)

class FreeSpaceWidget(QFrame):
    def __init__(self, size: int, parent=None):
        super().__init__(parent)
        self.setObjectName("FreeSpaceBlock")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 15, 15, 15)
        title = QLabel(f"Unused Free Space ({size} bytes)")
        title.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(title)

class DataClusterWidget(QFrame):
    def __init__(self, cluster_id: int, size: int, parent=None):
        super().__init__(parent)
        self.setObjectName("DataClusterBlock")
        self.cluster_id = cluster_id

        layout = QVBoxLayout(self)
        layout.setContentsMargins(10, 10, 10, 10)

        id_label = QLabel(f"$DATA Cluster {cluster_id}")
        id_label.setObjectName("blockTitle")

        size_label = QLabel(f"{size} bytes")
        size_label.setAlignment(Qt.AlignmentFlag.AlignRight)

        layout.addWidget(id_label)
        layout.addWidget(size_label)

class ClusterMappingWidget(QWidget):
    def __init__(self, clusters_data: list, parent=None):
        super().__init__(parent)
        self.setObjectName("ClusterMappingPanel")

        layout = QVBoxLayout(self)
        layout.setContentsMargins(15, 10, 15, 10)

        title = QLabel("Cluster Runlist")
        title.setObjectName("blockTitle")

        self.table = QTableWidget()
        self.table.setColumnCount(4)
        self.table.setHorizontalHeaderLabels(["Fragmento", "Cluster Inicial (LCN)", "Longitud (Clústeres)", "Sparse"])
        verticalHeader = self.table.verticalHeader()
        assert verticalHeader is not None
        verticalHeader.setVisible(False)
        self.table.setEditTriggers(QTableWidget.EditTrigger.NoEditTriggers)

        header = self.table.horizontalHeader()
        assert header is not None
        header.setSectionResizeMode(QHeaderView.ResizeMode.Stretch)

        self.table.setRowCount(len(clusters_data))
        for i, run in enumerate(clusters_data):
            fragment_item = QTableWidgetItem(str(i + 1))
            start_item = QTableWidgetItem(str(run.cluster_offset))
            length_item = QTableWidgetItem(str(run.cluster_count))
            sparse_item = QTableWidgetItem("Sí" if run.is_sparse else "No")

            sparse_item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)

            self.table.setItem(i, 0, fragment_item)
            self.table.setItem(i, 1, start_item)
            self.table.setItem(i, 2, length_item)
            self.table.setItem(i, 3, sparse_item)

        if clusters_data:
            self.table.setFixedHeight(self.table.rowHeight(0) * (len(clusters_data) + 1) + 2)

        layout.addWidget(title)
        layout.addWidget(self.table)
