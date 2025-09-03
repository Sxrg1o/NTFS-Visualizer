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
        try:
            boot_sector = bindings.ntfs_get_boot_sector(self.context)

            oem_id_bytes = struct.pack('<Q', boot_sector.oem_name)
            oem_id_str = oem_id_bytes.decode('ascii', errors='ignore').strip()

            serial_str = f"{boot_sector.serial_number:016X}"
            serial_str_formatted = ' '.join(serial_str[i:i+2] for i in range(0, len(serial_str), 2))

            display_data = [
                ("Jump Instruction", ' '.join(f'{b:02X}' for b in boot_sector.jump_instruction), "0-2"),
                ("OEM ID", oem_id_str, "3-10"),
                ("Bytes Per Sector", str(boot_sector.bytes_x_sector), "11-12"),
                ("Sectors Per Cluster", str(boot_sector.sectors_x_cluster), "13"),
                ("Total Sectors", str(boot_sector.sectors_x_volume), "40-47"),
                ("MFT Cluster Number", str(boot_sector.cluster_MFT_start), "48-55"),
                ("MFT Mirror Cluster Number", str(boot_sector.cluster_MFTMirr_start), "56-63"),
                ("Serial Number", serial_str_formatted, "72-79"),
            ]
            return display_data
        except Exception as e:
            print(f"Error [Logic]: No se pudo procesar el boot sector: {e}")
            return None

    def get_raw_boot_sector_bytes(self) -> bytes:
        try:
            raw_bytes = bindings.ntfs_get_boot_sector_raw_bytes(self.context)
            return raw_bytes
        except Exception as e:
            print(f"Error [Logic]: No se pudo obtener los bytes del boot sector: {e}")
            return b''

    def get_raw_boot_sector_hexdump(self):
        try:
            raw_bytes = bindings.ntfs_get_boot_sector_raw_bytes(self.context)
            return self._format_bytes_to_hexdump(raw_bytes)
        except Exception as e:
            print(f"Error [Logic]: No se pudo generar el hexdump del boot sector: {e}")
            return "Error al generar el hexdump."

    def _format_bytes_to_hexdump(self, raw_bytes: bytes) -> str:
        hex_lines = []
        bytes_per_line = 16
        for i in range(0, len(raw_bytes), bytes_per_line):
            chunk = raw_bytes[i:i + bytes_per_line]

            hex_part = ' '.join(f"{b:02x}" for b in chunk)
            ascii_part = ''.join(chr(b) if 32 <= b < 127 else '.' for b in chunk)

            hex_lines.append(f"{i:08x}  {hex_part:<49} |{ascii_part}|")

        return "\n".join(hex_lines)
