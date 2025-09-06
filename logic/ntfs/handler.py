import bindings
import struct
import math

def initialize_filesystem(file_path: str):
    try:
        print("Logic: Creando contexto C++...")
        context = bindings.create_context(file_path, False)
        if not context:
            print("Error [Logic]: C++ no pudo crear el contexto (el archivo podría no existir o estar bloqueado).")
            return None

        print("Logic: Verificando que sea un sistema de archivos NTFS...")
        if not bindings.verify_filesystem(context, "NTFS"):
            print("Error [Logic]: La imagen no parece ser un sistema de archivos NTFS válido.")
            return None

        print("Logic: Inicializando metadata de NTFS (Boot Sector, $Volume, $AttrDef)...")
        if not bindings.ntfs_initialize(context):
            print("Error [Logic]: Falló la inicialización de la metadata de NTFS.")
            return None

        print("Logic: ¡Inicialización completa! Creando manejador de lógica.")
        return NTFSHandler(context)

    except Exception as e:
        print(f"Error inesperado durante la inicialización: {e}")
        return None

class NTFSHandler:
    def __init__(self, context):
        self.context = context
        self._volume_stats = None
        self._cluster_counts = None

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

    def get_volume_statistics(self, **kwargs) -> dict:
        """
        Calcula y devuelve las estadísticas generales del volumen.
        Esta función es un ejemplo perfecto de la capa de Lógica:
        obtiene datos crudos del backend y los procesa en un formato
        legible y útil para la GUI.
        """
        if self._volume_stats:
            return self._volume_stats

        try:
            boot_sector = bindings.ntfs_get_boot_sector(self.context)

            cluster_size = boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster
            total_clusters = boot_sector.sectors_x_volume // boot_sector.sectors_x_cluster
            total_size_bytes = total_clusters * cluster_size

            counts = self._calculate_cluster_counts(total_clusters)

            used_space_bytes = counts['used'] * cluster_size
            free_space_bytes = counts['free'] * cluster_size

            self._volume_stats = {
                "total_size": self._format_bytes(total_size_bytes),
                "used_space": self._format_bytes(used_space_bytes),
                "free_space": self._format_bytes(free_space_bytes),
                "cluster_size": self._format_bytes(cluster_size),
                "total_clusters": f"{total_clusters:,}",
                "used_clusters": f"{counts['used']:,}",
                "free_clusters": f"{counts['free']:,}",
                "bad_clusters": f"{counts['bad']:,}",
            }
            return self._volume_stats

        except Exception as e:
            print(f"Error [Logic]: No se pudieron calcular las estadísticas del volumen: {e}")
            return {}

    def get_cluster_statuses(self, chunk_index: int) -> list:
        """
        Obtiene el estado de un bloque de clústeres.
        La GUI nos pasa directamente el chunk_index que C++ necesita.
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

    def _calculate_cluster_counts(self, total_clusters: int) -> dict:
        """
        Helper para contar todos los clústeres.
        Ahora itera por chunks, de la misma forma que lo hace la GUI.
        """
        if self._cluster_counts:
            return self._cluster_counts

        counts = {'used': 0, 'free': 0, 'bad': 0}

        boot_sector = bindings.ntfs_get_boot_sector(self.context)
        bytes_per_cluster = boot_sector.bytes_x_sector * boot_sector.sectors_x_cluster
        clusters_per_chunk = bytes_per_cluster

        if clusters_per_chunk == 0:
            return counts

        total_chunks = math.ceil(total_clusters / clusters_per_chunk)

        for chunk_num in range(total_chunks):
            statuses = self.get_cluster_statuses(chunk_num)

            for status in statuses:
                if status == bindings.ClusterStatusType.USED:
                    counts['used'] += 1
                elif status == bindings.ClusterStatusType.FREE:
                    counts['free'] += 1
                elif status == bindings.ClusterStatusType.BAD:
                    counts['bad'] += 1

        self._cluster_counts = counts
        return self._cluster_counts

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
