#ifndef ATTR_PROC_H
#define ATTR_PROC_H

//#include <pybind11/pybind11.h>
#include "data_structures.h"
#include "read.h"
#include "entryProc.h"
#include "clusterProc.h"
#include <unordered_map>

//namespace py = pybind11;

struct idxNode;

typedef struct {
    int64_t cluster_offset;
    uint64_t cluster_count;
    bool is_sparse;
} dataRun;

typedef struct {
    bool is_resident;
    uint64_t resident_offset;
    uint64_t logical_size;
    std::vector<dataRun> runs;
} dataAttr;

typedef struct {
    std::string name;
    uint32_t flags;
    uint64_t min_size;
    uint64_t max_size;
} attrDefEntry;

// B-Tree nodes with specific types 
typedef struct {
    idxEntry_head head;
    std::vector<uint8_t> content;       // Content will be processed depending on the type
    uint64_t child_vcn;
    std::shared_ptr<idxNode> child;
} idxEntry;

typedef struct idxNode {
    idxNode_head head;
    std::vector<idxEntry> entries;
} idxNode;

typedef struct {
    idxRecord_head head;
    idxNode node;
} idxRecord;

typedef struct {
    idxRoot_head head;
    idxNode node; // Always has just one node (root)
} idxRoot;

uint64_t read_var_length_number(const uint8_t*, uint8_t);
mftAttr* find_attribute(mftEntry &, uint32_t, uint32_t);
dataAttr read_data_attribute(const std::unique_ptr<Reader>&, mftAttr*, uint64_t);
std::vector<uint8_t> read_data_portion(const std::unique_ptr<Reader>&, const dataAttr&, uint64_t, uint64_t, uint64_t);
std::string get_file_name(mftEntry);
standardInfo get_stdinf_data(mftAttr*, uint64_t);
std::string get_attr_name(uint32_t);
std::string get_file_permissions_string(uint32_t);
void get_attr_def_info();
void get_volume_info();
std::string get_attr_custom_name(mftAttr*, uint64_t);
idxRoot_head read_index_root_header(mftAttr*, uint64_t);
idxNode_head get_index_node_header();
idxEntry_head get_index_entry_header();
idxEntry get_index_entry(bool);
idxNode get_index_node(bool);
idxRecord get_index_record(mftAttr*, uint64_t, uint64_t);
mftAttr* find_attr_name(mftEntry &, uint32_t, std::string);
idxRoot get_index(uint64_t, std::string);

extern std::unique_ptr<Reader> global_reader;
extern ntfsImage image;

#endif