import bindings
import struct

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
