import bindings
import struct
from typing import List, Tuple, Optional
from logic.ntfs.models import (BootSectorInfo, BootSectorField, DataAreaInfo,
                                ClusterChunk, ClusterStatus, MFTEntry, AttributeSummary,
                                MFTEntryLayoutDetail, DataRunDetail, AttributeListEntryDetail,
                                AttributeLayoutDetail, IndexTreeDisplayNode,
                                StandardInfoAttr, FileNameAttr, AttributeDetail, UnparsedAttribute)

def initialize_filesystem(file_path: str):
    try:
        context = bindings.create_context(file_path, False)
        if not context:
            print("Error [Logic]: C++ no pudo crear el contexto (el archivo podría no existir o estar bloqueado).")
            return None

        if not bindings.verify_filesystem(context, "NTFS"):
            print("Error [Logic]: La imagen no parece ser un sistema de archivos NTFS válido.")
            return None

        if not bindings.ntfs_initialize(context):
            print("Error [Logic]: Falló la inicialización de la metadata de NTFS.")
            return None

        return NTFSHandler(context)

    except Exception as e:
        print(f"Error inesperado durante la inicialización: {e}")
        return None

class NTFSHandler:
    def __init__(self, context):
        self.context = context
        self._global_info_cache = None
        self.ATTRIBUTE_PARSERS = {
            0x10: self._parse_standard_info,
            0x30: self._parse_file_name,
        }

    def get_boot_sector_info(self) -> BootSectorInfo | None:
        try:
            boot_sector_raw = bindings.ntfs_get_boot_sector(self.context)
            raw_bytes = bindings.ntfs_get_boot_sector_raw_bytes(self.context)

            oem_id_bytes = struct.pack('<Q', boot_sector_raw.oem_name)
            oem_id_str = oem_id_bytes.decode('ascii', errors='ignore').strip()

            serial_str = f"{boot_sector_raw.serial_number:016X}"
            serial_str_formatted = ' '.join(serial_str[i:i+2] for i in range(0, len(serial_str), 2))

            raw_entry_size = boot_sector_raw.entry_size

            if raw_entry_size > 127:
                signed_entry_size = raw_entry_size - 256
            else:
                signed_entry_size = raw_entry_size

            if signed_entry_size < 0:
                real_entry_size = 1 << -signed_entry_size
            else:
                bytes_per_cluster = boot_sector_raw.bytes_x_sector * boot_sector_raw.sectors_x_cluster
                real_entry_size = signed_entry_size * bytes_per_cluster

            mft_entry_size_str = f"{real_entry_size} bytes"

            index_size_str = f"{boot_sector_raw.index_size} clusters ({boot_sector_raw.index_size * boot_sector_raw.bytes_x_sector * boot_sector_raw.sectors_x_cluster} bytes)"

            fields = [
                BootSectorField("Jump Instruction", ' '.join(f'{b:02X}' for b in boot_sector_raw.jump_instruction), 0, 3),
                BootSectorField("OEM ID", oem_id_str, 3, 8),
                BootSectorField("Bytes Per Sector", str(boot_sector_raw.bytes_x_sector), 11, 2),
                BootSectorField("Sectors Per Cluster", str(boot_sector_raw.sectors_x_cluster), 13, 1),
                BootSectorField("Total Sectors", str(boot_sector_raw.sectors_x_volume), 40, 8),
                BootSectorField("MFT Cluster Number", str(boot_sector_raw.cluster_MFT_start), 48, 8),
                BootSectorField("MFT Mirror Cluster Number", str(boot_sector_raw.cluster_MFTMirr_start), 56, 8),
                BootSectorField("Size of MFT Entry", f"{mft_entry_size_str}", 64, 1),
                BootSectorField("Size of Index Record", f"{index_size_str}", 68, 1),
                BootSectorField("Serial Number", serial_str_formatted, 72, 8)
            ]

            return BootSectorInfo(fields=fields, raw_bytes=raw_bytes)

        except Exception as e:
            print(f"Error [Logic]: No se pudo procesar el boot sector: {e}")
            return None

    def get_data_area_info(self) -> DataAreaInfo | None:
        try:
            boot_sector = bindings.ntfs_get_boot_sector(self.context)
            total_clusters = boot_sector.sectors_x_volume // boot_sector.sectors_x_cluster
            cluster_size_bytes = boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster

            return DataAreaInfo(
                total_clusters=total_clusters,
                cluster_size_bytes=cluster_size_bytes,
                total_size_bytes=total_clusters * cluster_size_bytes,
                clusters_per_page=(boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster) // 4
            )
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener la información del área de datos: {e}")
            return None

    def get_cluster_chunk(self, chunk_index: int) -> ClusterChunk | None:
        try:
            status_obj = bindings.ntfs_get_cluster_status_chunk(self.context, chunk_index)
            statuses = [ClusterStatus(s) for s in status_obj.clusters]

            counts = {ClusterStatus.USED: 0, ClusterStatus.FREE: 0, ClusterStatus.BAD: 0}
            for status in statuses:
                if status in counts:
                    counts[status] += 1

            info = self.get_data_area_info()
            if not info: return None

            start_index = chunk_index * info.clusters_per_page

            return ClusterChunk(
                start_cluster_index=start_index,
                statuses=statuses,
                used_clusters=counts[ClusterStatus.USED],
                free_clusters=counts[ClusterStatus.FREE],
                bad_clusters=counts[ClusterStatus.BAD]
            )
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener el chunk de clusters {chunk_index}: {e}")
            return None

    def get_raw_cluster_bytes(self, cluster_number: int) -> bytes:
        try:
            return bindings.ntfs_get_cluster_raw_bytes(self.context, cluster_number)
        except Exception as e:
            print(f"Error [Logic]: No se pudo leer el clúster {cluster_number}: {e}")
            return b''

    def get_mft_entries_paginated(self, start_entry: int, count: int) -> Tuple[List[MFTEntry], int]:
        try:
            summaries_cpp, slots_checked = bindings.ntfs_get_mft_summary_paginated(self.context, start_entry, count)

            entries_dto = []
            for summary_cpp in summaries_cpp:
                entry_dto = MFTEntry(
                    entry_number=summary_cpp.entry_number,
                    file_name=summary_cpp.file_name,
                    permissions=summary_cpp.permissions_string,
                )

                for attr_summary_cpp in summary_cpp.attributes:
                    entry_dto.attributes.append(AttributeSummary(
                        type_code=attr_summary_cpp.type_code,
                        attr_id=attr_summary_cpp.attr_id,
                        is_non_resident=attr_summary_cpp.is_non_resident,
                        type_name=attr_summary_cpp.type_name,
                        length=attr_summary_cpp.length,
                        name_length=attr_summary_cpp.name_length,
                        flags=attr_summary_cpp.flags,
                        custom_name=attr_summary_cpp.custom_name
                    ))
                entries_dto.append(entry_dto)

            return entries_dto, slots_checked
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener el resumen de entradas MFT: {e}")
            return [], 0

    def get_parsed_attribute_detail(self, entry_number: int, attr_summary: AttributeSummary) -> Optional[dict]:
        parser_method = self.ATTRIBUTE_PARSERS.get(attr_summary.type_code)

        try:
            raw_bytes = bindings.ntfs_get_raw_attribute_bytes(
                self.context,
                entry_number,
                attr_summary.type_code,
                attr_summary.attr_id
            )
            if raw_bytes is None:
                raw_bytes = b''

            parsed_content = None
            if parser_method:
                parsed_content = parser_method(entry_number, attr_summary)
            else:
                unparsed_data = UnparsedAttribute(raw_bytes=raw_bytes if raw_bytes else b'')
                parsed_content = AttributeDetail(
                    summary=attr_summary,
                    attr=unparsed_data
                )

            return {
                'content': parsed_content,
                'raw_data': raw_bytes
            }

        except Exception as e:
            print(f"Error [Logic]: No se pudo parsear el atributo {attr_summary.type_name}: {e}")
            return None

    def get_mft_entry_layout(self, entry_number: int) -> Optional[MFTEntryLayoutDetail]:
        try:
            layout_dto_cpp = bindings.ntfs_get_mft_entry_layout(self.context, entry_number)

            attributes_dto = []
            for attr_layout_cpp in layout_dto_cpp.attributes:
                special_data_dto = None

                if attr_layout_cpp.type == bindings.SpecialDataType.DATA_RUNS:
                    special_data_dto = [
                        DataRunDetail(
                            cluster_offset=run.cluster_offset,
                            cluster_count=run.cluster_count,
                            is_sparse=run.is_sparse
                        ) for run in attr_layout_cpp.data_runs
                    ]
                elif attr_layout_cpp.type == bindings.SpecialDataType.ATTR_LIST:
                    special_data_dto = [
                        AttributeListEntryDetail(
                            type_name=entry.name,
                            mft_reference=entry.mft_reference,
                            id=entry.id
                        ) for entry in attr_layout_cpp.attribute_list
                    ]

                attributes_dto.append(AttributeLayoutDetail(
                    header=attr_layout_cpp.header,
                    name=attr_layout_cpp.name,
                    custom_name=attr_layout_cpp.custom_name,
                    special_data=special_data_dto
                ))

            return MFTEntryLayoutDetail(
                header=layout_dto_cpp.header,
                attributes=attributes_dto,
                free_space_size=layout_dto_cpp.free_space_size
            )
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener el layout de la entrada MFT: {e}")
            return None

    def get_raw_attribute_bytes(self, entry_number, attr_type, attr_id):
        try:
            return bindings.ntfs_get_raw_attribute_bytes(self.context, entry_number, attr_type, attr_id)
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener los bytes del atributo: {e}")
            return None

    def _parse_standard_info(self, entry_number: int, attr_summary: AttributeSummary) -> AttributeDetail:
        binding_obj = bindings.ntfs_parse_standard_info(self.context, entry_number, attr_summary.type_code, attr_summary.attr_id)

        stdinf = StandardInfoAttr(
            creation_time=binding_obj.creation_time,
            modified_time=binding_obj.modified_time,
            mft_modified_time=binding_obj.mft_modified_time,
            accessed_time=binding_obj.accessed_time,
            dos_perms=binding_obj.dos_perms,
            max_version=binding_obj.max_version,
            version=binding_obj.version,
            security_id=binding_obj.security_id,
            owner_id=binding_obj.owner_id
        )

        return AttributeDetail(
            summary = attr_summary,
            attr = stdinf
        )

    def _parse_file_name(self, entry_number: int, attr_summary: AttributeSummary) -> AttributeDetail:
        binding_obj = bindings.ntfs_parse_file_name(self.context, entry_number, attr_summary.type_code, attr_summary.attr_id)

        filename = FileNameAttr(
            parent_reference=binding_obj.parent_reference,
            creation_time=binding_obj.creation_time,
            modified_time=binding_obj.modified_time,
            mft_modified_time=binding_obj.mft_modified_time,
            accessed_time=binding_obj.accessed_time,
            alloc_size=binding_obj.alloc_size,
            real_size=binding_obj.real_size,
            flags=binding_obj.flags,
            name_length=binding_obj.name_length
        )

        return AttributeDetail(
            summary = attr_summary,
            attr = filename
        )

    def get_index_tree_for_entry(self, entry_number: int, name: str) -> IndexTreeDisplayNode | None:
        try:
            raw_index_root = bindings.ntfs_get_index_tree(self.context, entry_number, name)
            if not raw_index_root:
                return None

            root_details = {
                "Type": raw_index_root.head.type,
                "Collation Rule": raw_index_root.head.collation_rule,
                "Name": raw_index_root.name
            }
            root_node = IndexTreeDisplayNode(
                type_name='ROOT',
                display_text='Index Root',
                details=root_details
            )

            self._populate_display_node(raw_index_root.node, root_node, raw_index_root.name)

            return root_node

        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener el árbol de índice para la entrada {entry_number}: {e}")
            return None

    def _populate_display_node(self, cxx_node, parent_display_node: IndexTreeDisplayNode, attribute_name: str):
        if not cxx_node:
            return

        node_details = {
            "Start Offset": cxx_node.head.start_off,
            "Flags": cxx_node.head.flags
        }
        current_display_node = IndexTreeDisplayNode(
            type_name='NODE',
            display_text=f'Node @ {cxx_node.head.start_off}',
            details=node_details,
            parent=parent_display_node
        )
        parent_display_node.children.append(current_display_node)

        for entry in cxx_node.entries:
            file_ref_bytes = entry.head.file_ref
            file_ref_str = f"{int.from_bytes(file_ref_bytes, 'little')}"
            entry_name = ""

            if attribute_name == "$I30" and entry.content:
                try:
                    content_bytes = bytes(entry.content)
                    entry_name = bindings.ntfs_get_filename_from_content(content_bytes)
                except Exception as e:
                    entry_name = f"[Python Error: {e}]"

            if entry_name:
                entry_display_text = f"{entry_name} (Ref: {file_ref_str})"
            else:
                entry_display_text = f"Entry (Ref: {file_ref_str})"

            entry_details = {
                "Stream Length": entry.head.length_stream,
                "Entry Length": entry.head.length_entry,
                "Flags": entry.head.flags,
                "File Reference": file_ref_str
            }
            if entry_name:
                entry_details["Name"] = entry_name

            entry_node = IndexTreeDisplayNode(
                type_name='ENTRY',
                display_text=entry_display_text,
                details=entry_details,
                parent=current_display_node
            )
            current_display_node.children.append(entry_node)

            if entry.child:
                self._populate_display_node(entry.child, entry_node, attribute_name)
