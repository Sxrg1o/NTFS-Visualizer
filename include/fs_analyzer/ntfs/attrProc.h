#ifndef ATTR_PROC_H
#define ATTR_PROC_H

#include "ntfs_structures.h"
#include "../core/read.h"
#include "entryProc.h"
#include "clusterProc.h"

uint64_t read_var_length_number(const uint8_t*, uint8_t);
MFTAttr* find_attribute(MFTEntry &, uint32_t, uint32_t);
DataAttr read_data_attribute(FileSystemContext&, MFTAttr*, uint64_t);
std::vector<uint8_t> read_data_portion(FileSystemContext&, const DataAttr&, uint64_t, uint64_t, uint64_t);
std::string get_file_name(FileSystemContext&, MFTEntry&);
StandardInfoAttr get_stdinf_data(FileSystemContext&, MFTAttr*, uint64_t);
std::string get_attr_name(FileSystemContext&, uint32_t);
std::string get_file_permissions_string(MFTEntry&, StandardInfoAttr);
std::string get_attr_custom_name(FileSystemContext&, MFTAttr*, uint64_t);
MFTAttr* find_attr_name(FileSystemContext&, MFTEntry &, uint32_t, std::string);
std::vector<AttrListAttr> get_attribute_list_attr(const std::vector<uint8_t>&);
std::string convert_encoding_iconv(const std::vector<uint8_t>&, const char*, const char*);

#endif
