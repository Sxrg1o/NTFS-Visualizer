#ifndef ATTR_PROC_H
#define ATTR_PROC_H

//#include <pybind11/pybind11.h>
#include "ntfs_structures.h"
#include "../core/read.h"
#include "entryProc.h"
#include "clusterProc.h"
#include <unordered_map>

//namespace py = pybind11;

struct IdxNode;

typedef struct {
    int64_t cluster_offset;
    uint64_t cluster_count;
    bool is_sparse;
} DataRun;

typedef struct {
    bool is_resident;
    uint64_t resident_offset;
    uint64_t logical_size;
    std::vector<DataRun> runs;
} DataAttr;

typedef struct {
    std::string name;
    uint32_t flags;
    uint64_t min_size;
    uint64_t max_size;
} AttrDefEntry;

// B-Tree nodes with specific types
typedef struct {
    IdxEntryHead head;
    std::vector<uint8_t> content;       // Content will be processed depending on the type
    uint64_t child_vcn;
    std::shared_ptr<IdxNode> child;
} IdxEntry;

typedef struct IdxNode {
    IdxNodeHead head;
    std::vector<IdxEntry> entries;
} IdxNode;

typedef struct {
    IdxRecordHead head;
    IdxNode node;
} IdxRecord;

typedef struct {
    IdxRootHead head;
    IdxNode node; // Always has just one node (root)
} IdxRoot;

uint64_t read_var_length_number(const uint8_t*, uint8_t);
MFTAttr* find_attribute(MFTEntry &, uint32_t, uint32_t);
DataAttr read_data_attribute(const std::unique_ptr<Reader>&, MFTAttr*, uint64_t);
std::vector<uint8_t> read_data_portion(const std::unique_ptr<Reader>&, const DataAttr&, uint64_t, uint64_t, uint64_t);
std::string get_file_name(MFTEntry);
StandardInfoAttr get_stdinf_data(MFTAttr*, uint64_t);
std::string get_attr_name(uint32_t);
std::string get_file_permissions_string(uint32_t);
void get_attr_def_info();
void get_volume_info();
std::string get_attr_custom_name(MFTAttr*, uint64_t);
IdxRootHead read_index_root_header(MFTAttr*, uint64_t);
IdxNodeHead get_index_node_header();
IdxEntryHead get_index_entry_header();
IdxEntry get_index_entry(bool);
IdxNode get_index_node(bool);
IdxRecord get_index_record(MFTAttr*, uint64_t, uint64_t);
MFTAttr* find_attr_name(MFTEntry &, uint32_t, std::string);
IdxRoot get_index(uint64_t, std::string);

extern NTFSImage image;

#endif
