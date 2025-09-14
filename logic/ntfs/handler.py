import bindings
import struct
import math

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

    def get_structured_boot_sector_data(self):
        """
        Devuelve una lista de diccionarios, donde cada uno describe un campo
        del Boot Sector. Esta es la única fuente de verdad para la GUI.
        """
        try:
            boot_sector = bindings.ntfs_get_boot_sector(self.context)

            oem_id_bytes = struct.pack('<Q', boot_sector.oem_name)
            oem_id_str = oem_id_bytes.decode('ascii', errors='ignore').strip()

            serial_str = f"{boot_sector.serial_number:016X}"
            serial_str_formatted = ' '.join(serial_str[i:i+2] for i in range(0, len(serial_str), 2))

            raw_entry_size = boot_sector.entry_size

            if raw_entry_size > 127:
                signed_entry_size = raw_entry_size - 256
            else:
                signed_entry_size = raw_entry_size

            if signed_entry_size < 0:
                real_entry_size = 1 << -signed_entry_size
            else:
                bytes_per_cluster = boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster
                real_entry_size = signed_entry_size * bytes_per_cluster

            mft_entry_size_str = f"{real_entry_size} bytes"

            index_size_str = f"{boot_sector.index_size} clusters ({boot_sector.index_size * boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster} bytes)"

            structure_definition = [
                {
                    "description": "Jump Instruction",
                    "value": ' '.join(f'{b:02X}' for b in boot_sector.jump_instruction),
                    "offset": 0, "size": 3
                },
                {
                    "description": "OEM ID",
                    "value": oem_id_str,
                    "offset": 3, "size": 8
                },
                {
                    "description": "Bytes Per Sector",
                    "value": str(boot_sector.bytes_x_sector),
                    "offset": 11, "size": 2
                },
                {
                    "description": "Sectors Per Cluster",
                    "value": str(boot_sector.sectors_x_cluster),
                    "offset": 13, "size": 1
                },
                {
                    "description": "Total Sectors",
                    "value": str(boot_sector.sectors_x_volume),
                    "offset": 40, "size": 8
                },
                {
                    "description": "MFT Cluster Number",
                    "value": str(boot_sector.cluster_MFT_start),
                    "offset": 48, "size": 8
                },
                {
                    "description": "MFT Mirror Cluster Number",
                    "value": str(boot_sector.cluster_MFTMirr_start),
                    "offset": 56, "size": 8
                },
                {
                    "description": "Size of MFT Entry",
                    "value": f"{mft_entry_size_str}",
                    "offset": 64, "size": 1
                },
                {
                    "description": "Size of Index Record",
                    "value": f"{index_size_str}",
                    "offset": 68, "size": 1
                },
                {
                    "description": "Serial Number",
                    "value": serial_str_formatted,
                    "offset": 72, "size": 8
                },
            ]

            return structure_definition

        except Exception as e:
            print(f"Error [Logic]: No se pudo procesar el boot sector: {e}")
            return []

    def get_raw_boot_sector_bytes(self) -> bytes:
        try:
            raw_bytes = bindings.ntfs_get_boot_sector_raw_bytes(self.context)
            return raw_bytes
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener los bytes del boot sector: {e}")
            return b''

    def get_pagination_info(self) -> dict:
        """
        Obtiene información global y de paginación.
        Calcula el tamaño de página dinámicamente.
        """
        if self._global_info_cache:
            return self._global_info_cache

        try:
            boot_sector = bindings.ntfs_get_boot_sector(self.context)

            total_clusters = boot_sector.sectors_x_volume // boot_sector.sectors_x_cluster

            clusters_per_page = (boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster) // 4

            cluster_size = boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster

            total_size = total_clusters * cluster_size

            self._global_info_cache = {
                'total_clusters': total_clusters,
                'clusters_per_page': clusters_per_page,
                'cluster_size': self._format_bytes(cluster_size),
                'total_size': self._format_bytes(total_size),
                'cluster_size_bytes': cluster_size
            }
            return self._global_info_cache
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener la información de paginación: {e}")
            return {}

    def get_data_for_chunk(self, chunk_index: int, cluster_size_bytes: int) -> dict:
        """
        Obtiene los datos y las estadísticas para un ÚNICO chunk/página.
        """
        try:
            statuses = self.get_cluster_statuses(chunk_index)

            counts = {'used': 0, 'free': 0, 'bad': 0}
            for status in statuses:
                if status == bindings.ClusterStatusType.USED:
                    counts['used'] += 1
                elif status == bindings.ClusterStatusType.FREE:
                    counts['free'] += 1
                elif status == bindings.ClusterStatusType.BAD:
                    counts['bad'] += 1

            if self._global_info_cache:
                used_space_bytes = counts['used'] * cluster_size_bytes
                free_space_bytes = counts['free'] * cluster_size_bytes

            stats_por_pagina = {
                "used_clusters": f"{counts['used']:,}",
                "free_clusters": f"{counts['free']:,}",
                "bad_clusters": f"{counts['bad']:,}",
                "used_space": self._format_bytes(used_space_bytes),
                "free_space": self._format_bytes(free_space_bytes)
            }

            return {
                "stats": stats_por_pagina,
                "statuses": statuses
            }
        except Exception as e:
            print(f"Error [Logic]: No se pudieron obtener datos para el chunk {chunk_index}: {e}")
            return {"stats": {}, "statuses": []}

    def get_cluster_statuses(self, chunk_index: int) -> list:
        """
        Este método se mantiene como un wrapper simple y rápido.
        """
        try:
            status_obj = bindings.ntfs_get_cluster_status_chunk(self.context, chunk_index)
            return status_obj.clusters
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener el estado para el chunk {chunk_index}: {e}")
            return []

    def get_raw_cluster_bytes(self, cluster_number: int) -> bytes:
        """
        Obtiene los bytes crudos de un único clúster.
        La GUI llamará a esto cuando el usuario haga clic en un clúster específico
        para mostrar su contenido en el HexView.
        """
        try:
            return bindings.ntfs_get_cluster_raw_bytes(self.context, cluster_number)
        except Exception as e:
            print(f"Error [Logic]: No se pudo leer el clúster {cluster_number}: {e}")
            return b''

    def _format_bytes(self, size_bytes: int) -> str:
        """
        Helper para formatear un tamaño en bytes a KB, MB, GB, etc.
        Esta es una tarea típica de la capa de Lógica: preparar datos para presentación.
        """
        if size_bytes == 0:
            return "0 B"
        size_name = ("B", "KB", "MB", "GB", "TB", "PB", "EB", "ZB", "YB")
        i = int(math.floor(math.log(size_bytes, 1024)))
        p = math.pow(1024, i)
        s = round(size_bytes / p, 2)
        return f"{s} {size_name[i]}"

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
                        'is_non_resident': is_non_resident,
                        'data_runs': []
                    }

                    if is_non_resident:
                        data_runs = bindings.ntfs_get_attribute_data_runs(self.context, entry, attr)
                        for run in data_runs:
                            run_dict = {
                                'start_cluster': run.cluster_offset,
                                'cluster_count': run.cluster_count,
                                'is_sparse': run.is_sparse
                            }
                            attr_dict['data_runs'].append(run_dict)

                    entry_dict['attributes'].append(attr_dict)

                processed_data['entries'].append(entry_dict)

        except Exception as e:
            print(f"Error [Logic]: No se pudieron procesar las entradas de la MFT: {e}")

        return processed_data

    def get_raw_attribute_bytes(self, entry_number, attr_type, attr_id):
        try:
            mft_entry_obj = bindings.ntfs_get_mft_entry(self.context, entry_number)

            if not mft_entry_obj or mft_entry_obj.number != entry_number:
                print(f"Error [Logic]: No se pudo encontrar la entrada MFT {entry_number}.")
                return None

            target_attr_obj = None
            for attr in mft_entry_obj.attrs:
                if attr.header.type == attr_type and attr.header.attr_id == attr_id:
                    target_attr_obj = attr
                    break

            if not target_attr_obj:
                print(f"Error [Logic]: No se encontró el atributo con tipo {attr_type} e ID {attr_id}.")
                return None

            return bindings.ntfs_get_raw_attribute_bytes(self.context, mft_entry_obj, target_attr_obj)

        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener los bytes del atributo: {e}")
            return None
