#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "../../include/fs_analyzer/core/dispatcher.h"
#include "../../include/fs_analyzer/core/context.h"
#include "../../include/fs_analyzer/ntfs/attrProc.h"
#include "../../include/fs_analyzer/ntfs/bootProc.h"
#include "../../include/fs_analyzer/ntfs/clusterProc.h"
#include "../../include/fs_analyzer/ntfs/entryProc.h"
#include "../../include/fs_analyzer/ntfs/idxProc.h"

namespace py = pybind11;

bool verify_filesystem(FileSystemContext& context, const std::string& expected_fs) {
    if (expected_fs != "NTFS") return false;
    return identify_filesystem(context) == FSType::FS_NTFS;
}

PYBIND11_MODULE(bindings, m) {

    // Essentials
    py::enum_<FSType>(m, "FSType")
        .value("FS_NTFS", FSType::FS_NTFS)
        .value("FS_UNKNOWN", FSType::FS_UNKNOWN)
        .export_values();

    py::class_<FileSystemContext>(m, "FileSystemContext");

    py::class_<BootSector>(m, "BootSector")
        .def(py::init<>())
        .def_readonly("bytes_x_sector", &BootSector::bytes_x_sector)
        .def_readonly("sectors_x_cluster", &BootSector::sectors_x_cluster); // Faltan más jaja

    m.def("create_context", &create_context,
              py::return_value_policy::take_ownership,
              "Crea el contexto a partir de una ruta de imagen.");

    m.def("verify_filesystem", &verify_filesystem,
            "Verifica si la imagen corresponde al tipo de FS esperado.");

    // NTFS

    m.def("ntfs_read_boot_sector", &read_boot_sector,
              "Lee el Boot Sector y lo guarda en el contexto.");

    m.def("ntfs_get_volume_info", &get_volume_info,
            "Lee la información del volumen y la guarda en el contexto.");

    m.def("ntfs_get_attr_def_info", &get_attr_def_info,
            "Lee las definiciones de atributos y las guarda en el contexto.");

    m.def("ntfs_get_boot_sector", &get_boot_sector,
            py::return_value_policy::copy,
            "Devuelve la estructura BootSector parseada.");

    m.def("ntfs_get_boot_sector_raw_bytes", [](const FileSystemContext& context) {
        const auto& bs = std::get<NTFSImage>(context.metadata).boot_sector_info;
        return py::bytes(reinterpret_cast<const char*>(&bs), sizeof(BootSector));
    }, "Devuelve los bytes crudos del Boot Sector.");


}
