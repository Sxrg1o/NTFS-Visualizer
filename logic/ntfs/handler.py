import bindings
import struct
from logic.ntfs.models import BootSectorInfo, BootSectorField, DataAreaInfo, ClusterChunk, ClusterStatus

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

    def get_mft_entry_details(self, start_entry: int, count: int) -> dict:
        """
        Procesa las entradas de la MFT y sus atributos, devolviendo una
        lista de diccionarios con la información detallada.
        """
        processed_data = {
            'entries': [],
            'slots_checked': 0
        }
        try:
            mft_entries, slots_checked = bindings.ntfs_get_mft_entries_paginated(self.context, start_entry, count)

            processed_data['slots_checked'] = slots_checked
            for entry in mft_entries:
                entry_dict = {
                    'entry_number': entry.number,
                    'file_name': bindings.ntfs_get_file_name(self.context, entry),
                    'flags_string': bindings.ntfs_get_permissions_string(self.context, entry),
                    'attributes': []
                }

                for attr in entry.attrs:
                    is_non_resident = attr.header.resident_flag != 0
                    attr_dict = {
                        'type_name': bindings.ntfs_get_attribute_name(self.context, attr.header.type),
                        'type_code': attr.header.type,
                        'attr_id': attr.header.attr_id,
                        'is_non_resident': is_non_resident
                    }

                    entry_dict['attributes'].append(attr_dict)

                processed_data['entries'].append(entry_dict)

        except Exception as e:
            print(f"Error [Logic]: No se pudieron procesar las entradas de la MFT: {e}")

        return processed_data

    def get_raw_attribute_bytes(self, entry_number, attr_type, attr_id):
        try:
            return bindings.ntfs_get_raw_attribute_bytes(self.context, entry_number, attr_type, attr_id)
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener los bytes del atributo: {e}")
            return None
