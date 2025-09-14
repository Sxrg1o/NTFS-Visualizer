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

    m.def("create_context", &create_context,
              py::return_value_policy::take_ownership,
              "Crea el contexto a partir de una ruta de imagen.");

    m.def("verify_filesystem", &verify_filesystem,
            "Verifica si la imagen corresponde al tipo de FS esperado.");

    /********************** NTFS *************************/

    // Boot Sector
    py::class_<BootSector>(m, "BootSector")
        .def(py::init<>())
        .def_property_readonly("jump_instruction", [](const BootSector &b) {
            return py::make_tuple(b.jump_instruction[0], b.jump_instruction[1], b.jump_instruction[2]);
        })
        .def_readonly("oem_name", &BootSector::oem_name)
        .def_readonly("bytes_x_sector", &BootSector::bytes_x_sector)
        .def_readonly("sectors_x_cluster", &BootSector::sectors_x_cluster)
        .def_readonly("reserved_sectors", &BootSector::reserved_sectors)
        .def_property_readonly("unused1", [](const BootSector &b) {
            return py::bytes(reinterpret_cast<const char*>(b.unused1), 5);
        })
        .def_readonly("media_descriptor", &BootSector::media_descriptor)
        .def_property_readonly("unused2", [](const BootSector &b) {
            return py::bytes(reinterpret_cast<const char*>(b.unused2), 18);
        })
        .def_readonly("sectors_x_volume", &BootSector::sectors_x_volume)
        .def_readonly("cluster_MFT_start", &BootSector::cluster_MFT_start)
        .def_readonly("cluster_MFTMirr_start", &BootSector::cluster_MFTMirr_start)
        .def_readonly("entry_size", &BootSector::entry_size)
        .def_property_readonly("unused3", [](const BootSector &b) {
            return py::bytes(reinterpret_cast<const char*>(b.unused3), 3);
        })
        .def_readonly("index_size", &BootSector::index_size)
        .def_property_readonly("unused4", [](const BootSector &b) {
            return py::bytes(reinterpret_cast<const char*>(b.unused4), 3);
        })
        .def_readonly("serial_number", &BootSector::serial_number)
        .def_readonly("unused5", &BootSector::unused5)
        .def_property_readonly("boot_code", [](const BootSector &b) {
            return py::bytes(reinterpret_cast<const char*>(b.boot_code), 426);
        })
        .def_readonly("signature", &BootSector::signature);

    m.def("ntfs_initialize", &initialize, "Inicializa el BootSector y lee AttrDef y VolumeInfo");

    m.def("ntfs_get_boot_sector", &get_boot_sector,
            py::return_value_policy::copy,
            "Devuelve la estructura BootSector parseada.");

    m.def("ntfs_get_boot_sector_raw_bytes", [](const FileSystemContext& context) {
        const auto& bs = std::get<NTFSImage>(context.metadata).boot_sector_info;
        return py::bytes(reinterpret_cast<const char*>(&bs), sizeof(BootSector));
    }, "Devuelve los bytes crudos del Boot Sector.");

    // Cluster Area
    py::enum_<ClusterStatus::Type>(m, "ClusterStatusType")
        .value("FREE", ClusterStatus::Type::FREE)
        .value("USED", ClusterStatus::Type::USED)
        .value("BAD", ClusterStatus::Type::BAD)
        .export_values();

    py::class_<ClusterStatus>(m, "ClusterStatus")
        .def(py::init<>())
        .def_readonly("clusters", &ClusterStatus::clusters);

    m.def("ntfs_get_cluster_status_chunk", &analyze_clusters,
            "Devuelve el estado (libre, usado, malo) de un bloque de clústeres.");

    m.def("ntfs_get_cluster_raw_bytes", [](FileSystemContext& context, uint64_t cluster_number) {
        std::vector<uint8_t> cluster_data = read_raw_cluster(context, cluster_number);
        return py::bytes(reinterpret_cast<const char*>(cluster_data.data()),cluster_data.size());
    }, "Devuelve los bytes crudos de un clúster específico.", py::arg("context"), py::arg("cluster_number"));

    // MFT Section
    py::class_<MFTAttrHeader>(m, "MFTAttrHeader")
        .def_readonly("type", &MFTAttrHeader::type)
        .def_readonly("length", &MFTAttrHeader::length)
        .def_readonly("resident_flag", &MFTAttrHeader::resident_flag)
        .def_readonly("attr_id", &MFTAttrHeader::attr_id)
        .def_readonly("name_length", &MFTAttrHeader::name_length);

    py::class_<MFTAttr>(m, "MFTAttr")
        .def_readonly("header", &MFTAttr::header);

    py::class_<MFTEntry>(m, "MFTEntry")
        .def(py::init<>())
        .def_readonly("header", &MFTEntry::header)
        .def_readonly("number", &MFTEntry::number)
        .def_readonly("attrs", &MFTEntry::attrs)
        .def_readonly("free_space", &MFTEntry::free_space);

    py::class_<DataRun>(m, "DataRun")
        .def(py::init<>())
        .def_readonly("cluster_offset", &DataRun::cluster_offset, "El LCN absoluto de inicio del run.")
        .def_readonly("cluster_count", &DataRun::cluster_count, "El número de clústeres contiguos en este run.")
        .def_readonly("is_sparse", &DataRun::is_sparse, "Indica si el run es disperso (no ocupa espacio real).");

    m.def("ntfs_get_mft_entries_paginated", &read_entries,
          "Devuelve una tupla (lista_de_entradas, espacios_comprobados).");

    m.def("ntfs_get_mft_entry", &read_mft_entry,
          "Devuelve una entrada MFT específica.");

    m.def("ntfs_get_attribute_data_runs",
        [](FileSystemContext& context, const MFTEntry& entry, MFTAttr& attr) -> std::vector<DataRun> {
            if (attr.header.resident_flag == ATTR_RESIDENT) return {};
            DataAttr data_attribute_info = read_data_attribute(context, &attr, entry.number);
            return data_attribute_info.runs;
        },
        "Decodifica y devuelve la lista de DataRuns para un atributo no residente.",
        py::arg("context"), py::arg("entry"), py::arg("attr")
    );

    m.def("ntfs_get_raw_attribute_bytes",
        [](FileSystemContext& context, const MFTEntry& entry, MFTAttr& attr) {
            DataAttr data_attribute_info = read_data_attribute(context, &attr, entry.number);
            std::vector<uint8_t> data = read_data_portion(context, data_attribute_info, 0, data_attribute_info.logical_size, entry.number);
            return py::bytes(reinterpret_cast<const char*>(data.data()),data.size());
        },
        "Decodifica y devuelve el contenido del atributo en bytes.",
        py::arg("context"), py::arg("entry"), py::arg("attr")
    );

    // Helpers

    m.def("ntfs_get_file_name", &get_file_name,
            "Obtiene el nombre del archivo a partir de una MFTEntry.");

    m.def("ntfs_get_permissions_string",
        [](FileSystemContext& context, MFTEntry& entry) -> std::string {
            std::string permissions = "";
            MFTAttr* stdinf_attr = find_attribute(entry, ATTR_STDINF, 0);
            if(stdinf_attr == nullptr)  {
                permissions = "No Permissions";
            } else {
                StandardInfoAttr stdinf = get_stdinf_data(context, stdinf_attr, entry.number);
                permissions = get_file_permissions_string(entry, stdinf);
            }
            return permissions;
        },
        "Obtiene el string de permisos a partir de una MFTEntry.",
        py::arg("context"), py::arg("entry")
    );

    m.def("ntfs_get_attribute_name", &get_attr_name,
            "Devuelve el nombre de un tipo de atributo (ej. '$DATA').");

    m.def("ntfs_get_attribute_custom_name", &get_attr_custom_name,
            "Devuelve el nombre personalizado de un atributo (ej. '$I30').");

    // Index

    py::class_<IdxRootHead>(m, "IdxRootHead")
        .def_readonly("type", &IdxRootHead::type)
        .def_readonly("collation_rule", &IdxRootHead::collation_rule);

    py::class_<IdxNodeHead>(m, "IdxNodeHead")
        .def_readonly("start_off", &IdxNodeHead::start_off)
        .def_readonly("flags", &IdxNodeHead::flags);

    py::class_<IdxEntryHead>(m, "IdxEntryHead")
        .def_readonly("length_stream", &IdxEntryHead::length_stream)
        .def_readonly("flags", &IdxEntryHead::flags)
        .def_property_readonly("file_ref", [](const IdxEntryHead& h) {
            return py::bytes(reinterpret_cast<const char*>(h.file_ref), 6);
        });

    auto idx_node_class = py::class_<IdxNode, std::shared_ptr<IdxNode>>(m, "IdxNode");
    auto idx_entry_class = py::class_<IdxEntry>(m, "IdxEntry");
    auto idx_root_class = py::class_<IdxRoot>(m, "IdxRoot");

    idx_node_class
        .def(py::init<>())
        .def_readonly("head", &IdxNode::head)
        .def_readonly("entries", &IdxNode::entries);

    idx_entry_class
        .def(py::init<>())
        .def_readonly("head", &IdxEntry::head)
        .def_readonly("content", &IdxEntry::content)
        .def_readonly("child", &IdxEntry::child);

    idx_root_class
        .def(py::init<>())
        .def_readonly("head", &IdxRoot::head)
        .def_readonly("node", &IdxRoot::node);

    m.def("ntfs_get_index_tree", &get_index,
            py::return_value_policy::copy,
            "Parsea y devuelve el B-Tree de un índice (ej. '$I30') para una entrada MFT.");

    // Attribute specific

    py::class_<StandardInfoAttr>(m, "StandardInfoAttr")
        .def(py::init<>())
        .def_readonly("creation_time", &StandardInfoAttr::creation_time)
        .def_readonly("modified_time", &StandardInfoAttr::modified_time)
        .def_readonly("mft_modified_time", &StandardInfoAttr::mft_modified_time)
        .def_readonly("accessed_time", &StandardInfoAttr::accessed_time)
        .def_readonly("dos_perms", &StandardInfoAttr::dos_perms);

    py::class_<FileNameAttr>(m, "FileNameAttr")
        .def(py::init<>())
        .def_readonly("parent_reference", &FileNameAttr::parent_reference)
        .def_readonly("creation_time", &FileNameAttr::creation_time)
        .def_readonly("modified_time", &FileNameAttr::modified_time)
        .def_readonly("mft_modified_time", &FileNameAttr::mft_modified_time)
        .def_readonly("accessed_time", &FileNameAttr::accessed_time)
        .def_readonly("alloc_size", &FileNameAttr::alloc_size)
        .def_readonly("real_size", &FileNameAttr::real_size)
        .def_readonly("flags", &FileNameAttr::flags)
        .def_readonly("name_length", &FileNameAttr::name_length);

    m.def("ntfs_parse_standard_info", &get_stdinf_data,
            "Parsea el contenido de un atributo $STANDARD_INFORMATION.");

}
