#ifndef ATTR_PROC_H
#define ATTR_PROC_H

//#include <pybind11/pybind11.h>
#include <unordered_map>

#include "ntfs_structures.h"
#include "../core/read.h"
#include "entryProc.h"
#include "clusterProc.h"


//namespace py = pybind11;

uint64_t read_var_length_number(const uint8_t*, uint8_t);
MFTAttr* find_attribute(MFTEntry &, uint32_t, uint32_t);
DataAttr read_data_attribute(FileSystemContext&, MFTAttr*, uint64_t);
std::vector<uint8_t> read_data_portion(FileSystemContext&, const DataAttr&, uint64_t, uint64_t, uint64_t);
std::string get_file_name(FileSystemContext&, MFTEntry);
StandardInfoAttr get_stdinf_data(FileSystemContext&, MFTAttr*, uint64_t);
std::string get_attr_name(FileSystemContext&, uint32_t);
std::string get_file_permissions_string(uint32_t);
void get_attr_def_info(FileSystemContext&);
void get_volume_info(FileSystemContext&);
std::string get_attr_custom_name(FileSystemContext&, MFTAttr*, uint64_t);
IdxRootHead read_index_root_header(FileSystemContext&, MFTAttr*, uint64_t);
IdxNodeHead get_index_node_header(FileSystemContext&);
IdxEntryHead get_index_entry_header(FileSystemContext&);
IdxEntry get_index_entry(FileSystemContext&, bool);
IdxNode get_index_node(FileSystemContext&, bool);
IdxRecord get_index_record(FileSystemContext&, MFTAttr*, uint64_t, uint64_t);
MFTAttr* find_attr_name(FileSystemContext&, MFTEntry &, uint32_t, std::string);
IdxRoot get_index(FileSystemContext&, uint64_t, std::string);

#endif
