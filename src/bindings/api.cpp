#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "fs_analyzer/core/dispatcher.h"
#include "fs_analyzer/core/context.h"
#include "fs_analyzer/utils/StructReader.h"
#include "fs_analyzer/ntfs/attrProc.h"
#include "fs_analyzer/ntfs/bootProc.h"
#include "fs_analyzer/ntfs/clusterProc.h"
#include "fs_analyzer/ntfs/entryProc.h"
#include "fs_analyzer/ntfs/idxProc.h"
#include "./api_contract.h"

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

    py::class_<FileSystemContext> context_class(m, "FileSystemContext");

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
    py::class_<MFTEntryHeader>(m, "MFTEntryHeader")
        .def(py::init<>())
        .def_readonly("signature", &MFTEntryHeader::signature)
        .def_readonly("flags", &MFTEntryHeader::flags)
        .def_readonly("used_size", &MFTEntryHeader::used_size)
        .def_readonly("alloc_size", &MFTEntryHeader::alloc_size)
        .def_readonly("first_attr_off", &MFTEntryHeader::first_attr_off);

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

    py::class_<AttributeListEntry>(m, "AttributeListEntry")
        .def(py::init<>())
        .def_readonly("type", &AttributeListEntry::type)
        .def_readonly("mft_reference", &AttributeListEntry::mft_reference)
        .def_readonly("id", &AttributeListEntry::id)
        .def_readonly("name", &AttributeListEntry::name);

    py::enum_<SpecialDataType>(m, "SpecialDataType")
        .value("NONE", SpecialDataType::NONE)
        .value("DATA_RUNS", SpecialDataType::DATA_RUNS)
        .value("ATTR_LIST", SpecialDataType::ATTR_LIST)
        .export_values();

    py::class_<AttributeLayout>(m, "AttributeLayout")
        .def(py::init<>())
        .def_readonly("header", &AttributeLayout::header)
        .def_readonly("name", &AttributeLayout::name)
        .def_readonly("custom_name", &AttributeLayout::custom_name)
        .def_readonly("type", &AttributeLayout::type)
        .def_readonly("data_runs", &AttributeLayout::data_runs)
        .def_readonly("attribute_list", &AttributeLayout::attribute_list);

    py::class_<MFTEntryLayout>(m, "MFTEntryLayout")
        .def(py::init<>())
        .def_readonly("header", &MFTEntryLayout::header)
        .def_readonly("attributes", &MFTEntryLayout::attributes)
        .def_readonly("free_space_size", &MFTEntryLayout::free_space_size);

    py::class_<AttributeSummary>(m, "AttributeSummary")
        .def_readonly("type_code", &AttributeSummary::type_code)
        .def_readonly("attr_id", &AttributeSummary::attr_id)
        .def_readonly("is_non_resident", &AttributeSummary::is_non_resident)
        .def_readonly("type_name", &AttributeSummary::type_name)
        .def_readonly("length", &AttributeSummary::length)
        .def_readonly("name_length", &AttributeSummary::name_length)
        .def_readonly("flags", &AttributeSummary::flags)
        .def_readonly("custom_name", &AttributeSummary::custom_name)
        .def_readonly("data_size", &AttributeSummary::data_size)
    ;

    py::class_<MFTEntrySummary>(m, "MFTEntrySummary")
        .def_readonly("entry_number", &MFTEntrySummary::entry_number)
        .def_readonly("file_name", &MFTEntrySummary::file_name)
        .def_readonly("permissions_string", &MFTEntrySummary::permissions_string)
        .def_readonly("data_size", &MFTEntrySummary::data_size)
        .def_readonly("attributes", &MFTEntrySummary::attributes);

    m.def("ntfs_get_mft_summary_paginated",
        [](FileSystemContext& context, int start, int count) {
            auto [raw_entries, slots_checked] = read_entries(context, start, count);
            std::vector<MFTEntrySummary> summaries;

            for(MFTEntry& entry : raw_entries) {
                MFTEntrySummary summary;
                summary.entry_number = entry.number;
                summary.file_name = get_file_name(context, entry);

                MFTAttr* data_attr = find_attribute(entry, ATTR_DATA, 0);
                summary.data_size = 0;
                if(data_attr) {
                    summary.data_size = data_attr->header.resident_flag == ATTR_RESIDENT
                        ? data_attr->content.resident_attr.size
                        : data_attr->content.non_resident_attr.actual_size;
                }

                MFTAttr* stdinf_attr = find_attribute(entry, ATTR_STDINF, 0);
                if(stdinf_attr) {
                    DataAttr data = read_data_attribute(context, stdinf_attr, 0);
                    auto bytes = read_data_portion(context, data, 0, data.logical_size, entry.number);

                    StandardInfoAttr stdinf;
                    if (!StructReader::from_bytes_flexible(stdinf, bytes)) {
                        std::cerr << "Error reading vector of bytes with flexible reader" << std::endl;
                    }
                    summary.permissions_string = get_file_permissions_string(entry, stdinf);
                } else {
                    summary.permissions_string = "N/A";
                }

                for(MFTAttr& attr : entry.attrs) {
                    uint64_t actual_content_size = 0;
                    if (attr.header.resident_flag == ATTR_RESIDENT) {
                        actual_content_size = attr.content.resident_attr.size;
                    } else {
                        actual_content_size = attr.content.non_resident_attr.actual_size;
                    }
                    summary.attributes.push_back({
                        attr.header.type,
                        attr.header.attr_id,
                        static_cast<bool>(attr.header.resident_flag),
                        get_attr_name(context, attr.header.type),
                        attr.header.length,
                        attr.header.name_length,
                        attr.header.flags,
                        get_attr_custom_name(context, &attr, entry.number),
                        actual_content_size
                    });
                }
                summaries.push_back(summary);
            }

            return py::make_tuple(summaries, slots_checked);
        },
        "Obtiene una lista de resúmenes de entradas MFT.",
        py::arg("context"), py::arg("start"), py::arg("count")
    );

    m.def("ntfs_get_mft_entry_layout",
        [](FileSystemContext& context, uint64_t entry_num) -> MFTEntryLayout {
            MFTEntry entry = read_mft_entry(context, entry_num);
            MFTEntryLayout layout;

            layout.header = entry.header;
            layout.free_space_size = entry.free_space;

            for (MFTAttr& attr : entry.attrs) {
                AttributeLayout attr_layout;
                attr_layout.header = attr.header;
                attr_layout.name = get_attr_name(context, attr.header.type);
                attr_layout.custom_name = get_attr_custom_name(context, &attr, entry.number);

                if (attr.header.type == ATTR_ATTR_LIST) {
                    DataAttr list_data_attr = read_data_attribute(context, &attr, entry.number);
                    std::vector<uint8_t> raw_content = read_data_portion(context, list_data_attr, 0, list_data_attr.logical_size, entry.number);
                    std::vector<AttrListAttr> list_entries_raw = get_attribute_list_attr(raw_content);

                    std::vector<AttributeListEntry> list_entries_api;
                    for (const auto& raw_entry : list_entries_raw) {
                        uint64_t ref = 0;
                        memcpy(&ref, raw_entry.file_reference, 6);
                        list_entries_api.push_back({raw_entry.type, ref, raw_entry.id, get_attr_name(context, raw_entry.type)});
                    }
                    attr_layout.type = SpecialDataType::ATTR_LIST;
                    attr_layout.attribute_list = list_entries_api;
                } else if (attr.header.resident_flag != ATTR_RESIDENT) {
                    DataAttr data_attribute_info = read_data_attribute(context, &attr, entry.number);
                    attr_layout.type = SpecialDataType::DATA_RUNS;
                    attr_layout.data_runs = data_attribute_info.runs;
                } else {
                    attr_layout.type = SpecialDataType::NONE;
                }

                layout.attributes.push_back(attr_layout);
            }
            return layout;
        },
        "Devuelve un 'mapa' estructural detallado de una entrada MFT.",
        py::arg("context"), py::arg("entry_num")
    );

    m.def("ntfs_get_raw_attribute_bytes",
        [](FileSystemContext& context, uint64_t entry_number, uint32_t attr_type, uint64_t attr_id, uint64_t offset, uint64_t length) {
            MFTEntry entry = read_mft_entry(context, entry_number);
            MFTAttr* attr = find_attribute(entry, attr_type, attr_id);
            if (!attr) return py::bytes("");
            DataAttr data_attribute_info = read_data_attribute(context, attr, entry.number);
            std::vector<uint8_t> data = read_data_portion(context, data_attribute_info, offset, length, entry.number);
            return py::bytes(reinterpret_cast<const char*>(data.data()), data.size());
        },
        "Decodifica y devuelve una porción del contenido del atributo en bytes.",
        py::arg("context"), py::arg("entry_number"), py::arg("attr_type"), py::arg("attr_id"), py::arg("offset"), py::arg("length")
    );

    // Index

    py::class_<IdxRootHead>(m, "IdxRootHead")
        .def_readonly("type", &IdxRootHead::type)
        .def_readonly("collation_rule", &IdxRootHead::collation_rule);

    py::class_<IdxNodeHead>(m, "IdxNodeHead")
        .def_readonly("start_off", &IdxNodeHead::start_off)
        .def_property_readonly("flags", [](const IdxNodeHead& h) {
            if(h.flags & IDX_NODE_CHILD) return "HAS CHILD";
            return "NO FLAGS";
        });

    py::class_<IdxEntryHead>(m, "IdxEntryHead")
        .def_readonly("length_stream", &IdxEntryHead::length_stream)
        .def_readonly("length_entry", &IdxEntryHead::length_entry)
        .def_property_readonly("flags", [](const IdxEntryHead& h) {
            std::string f = "";
            if(h.flags & IDX_SUBNODE) f += "HAS CHILD ";
            if(h.flags & IDX_LAST) f += "LAST NODE";
            if(f=="") f = "NO FLAGS";
            return f;
        })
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
        .def_readonly("node", &IdxRoot::node)
        .def_readonly("name", &IdxRoot::name);

    m.def("ntfs_get_index_tree", &get_index,
            py::return_value_policy::copy,
            "Parsea y devuelve el B-Tree de un índice (ej. '$I30') para una entrada MFT.");

    m.def("ntfs_get_filename_from_content", [](py::bytes buffer) -> std::string {
        std::string data = buffer;
        std::vector<uint8_t> content_vec(data.begin(), data.end());
        return get_file_name_from_idxentry(content_vec);
    }, "Extrae el nombre de archivo de un buffer de contenido de IdxEntry.");

    // Attribute specific

    py::class_<AttributeField>(m, "AttributeField")
        .def(py::init<>())
        .def_readonly("name", &AttributeField::name)
        .def_readonly("value", &AttributeField::value)
        .def_readonly("offset", &AttributeField::offset)
        .def_readonly("size", &AttributeField::size)
        .def_readonly("description", &AttributeField::description);

    m.def("ntfs_parse_standard_info",
        [](FileSystemContext& context, uint64_t entry_number, uint32_t attr_type, uint64_t attr_id) {
            MFTEntry entry = read_mft_entry(context, entry_number);
            MFTAttr* attr = find_attribute(entry, attr_type, attr_id);
            DataAttr data_attribute_info = read_data_attribute(context, attr, entry.number);
            std::vector<uint8_t> data = read_data_portion(context, data_attribute_info, 0, data_attribute_info.logical_size, entry.number);
            std::vector<AttributeField> fields;
            uint32_t current_offset = 0;
            StandardInfoAttr stdinf;
            if (!StructReader::from_bytes_flexible(stdinf, data)) {
                std::cerr << "Error reading vector of bytes with flexible reader" << std::endl;
            }
            fields.push_back({"creation_time", stdinf.creation_time, current_offset, sizeof(stdinf.creation_time), "Creation timestamp"});
            current_offset += sizeof(stdinf.creation_time);

            fields.push_back({"modified_time", stdinf.modified_time, current_offset, sizeof(stdinf.modified_time), "Last modification timestamp"});
            current_offset += sizeof(stdinf.modified_time);

            fields.push_back({"mft_modified_time", stdinf.mft_modified_time, current_offset, sizeof(stdinf.mft_modified_time), "MFT entry modification timestamp"});
            current_offset += sizeof(stdinf.mft_modified_time);

            fields.push_back({"accessed_time", stdinf.accessed_time, current_offset, sizeof(stdinf.accessed_time), "Last access timestamp"});
            current_offset += sizeof(stdinf.accessed_time);

            fields.push_back({"dos_perms", stdinf.dos_perms, current_offset, sizeof(stdinf.dos_perms), "DOS file permissions"});
            current_offset += sizeof(stdinf.dos_perms);

            fields.push_back({"max_version", stdinf.max_version, current_offset, sizeof(stdinf.max_version), "Maximum version number"});
            current_offset += sizeof(stdinf.max_version);

            fields.push_back({"version", stdinf.version, current_offset, sizeof(stdinf.version), "Current version number"});
            current_offset += sizeof(stdinf.version);

            fields.push_back({"owner_id", stdinf.owner_id, current_offset, sizeof(stdinf.owner_id), "Owner ID"});
            current_offset += sizeof(stdinf.owner_id);

            fields.push_back({"security_id", stdinf.security_id, current_offset, sizeof(stdinf.security_id), "Security ID"});
            current_offset += sizeof(stdinf.security_id);

            return fields;
        },
        "Parsea el contenido de un atributo $STANDARD_INFORMATION.",
        py::arg("context"), py::arg("entry_number"), py::arg("attr_type"), py::arg("attr_id")
    );

    m.def("ntfs_parse_file_name",
        [](FileSystemContext& context, uint64_t entry_number, uint32_t attr_type, uint64_t attr_id) {
            MFTEntry entry = read_mft_entry(context, entry_number);
            MFTAttr* attr = find_attribute(entry, attr_type, attr_id);
            DataAttr data_attribute_info = read_data_attribute(context, attr, entry.number);
            std::vector<uint8_t> data = read_data_portion(context, data_attribute_info, 0, data_attribute_info.logical_size, entry.number);
            FileNameAttr filename;
            if (!StructReader::from_bytes_flexible(filename, data)) {
                std::cerr << "Error reading vector of bytes with flexible reader" << std::endl;
            }
            std::vector<AttributeField> fields;
            uint32_t current_offset = 0;

            fields.push_back({"parent_reference", std::string(std::to_string(*reinterpret_cast<uint64_t*>(filename.parent_reference))),
                current_offset, sizeof(filename.parent_reference) + sizeof(filename.seq_number), "Parent directory reference"});
            current_offset += sizeof(filename.parent_reference) + sizeof(filename.seq_number);

            fields.push_back({"creation_time", filename.creation_time, current_offset, sizeof(filename.creation_time), "Creation timestamp"});
            current_offset += sizeof(filename.creation_time);

            fields.push_back({"modified_time", filename.modified_time, current_offset, sizeof(filename.modified_time), "Last modification timestamp"});
            current_offset += sizeof(filename.modified_time);

            fields.push_back({"mft_modified_time", filename.mft_modified_time, current_offset, sizeof(filename.mft_modified_time), "MFT entry modification timestamp"});
            current_offset += sizeof(filename.mft_modified_time);

            fields.push_back({"accessed_time", filename.accessed_time, current_offset, sizeof(filename.accessed_time), "Last access timestamp"});
            current_offset += sizeof(filename.accessed_time);

            fields.push_back({"alloc_size", filename.alloc_size, current_offset, sizeof(filename.alloc_size), "Allocated size"});
            current_offset += sizeof(filename.alloc_size);

            fields.push_back({"real_size", filename.real_size, current_offset, sizeof(filename.real_size), "Real size"});
            current_offset += sizeof(filename.real_size);

            fields.push_back({"flags", filename.flags, current_offset, sizeof(filename.flags), "File flags"});
            current_offset += sizeof(filename.flags);

            fields.push_back({"name_length", static_cast<uint64_t>(filename.name_length), current_offset, sizeof(filename.name_length), "Filename length"});
            current_offset += sizeof(filename.name_length);

            return fields;
        },
        "Parsea el contenido de un atributo $FILE_NAME.",
        py::arg("context"), py::arg("entry_number"), py::arg("attr_type"), py::arg("attr_id")
    );

}
