#ifndef ENTRY_PROC_H
#define ENTRY_PROC_H

// #include <pybind11/pybind11.h>
#include "ntfs_structures.h"
#include "../core/read.h"

//namespace py = pybind11;

typedef struct {
    MFTAttrHeader header;
    uint64_t offset;   // Offset from beginning of entry
    union {
        ResidentData resident_attr;
        NonResidentData non_resident_attr;
    } content;
} MFTAttr;

typedef struct {
    MFTEntryHeader header;
    std::vector<MFTAttr> attrs;
    uint64_t free_space;
    uint64_t number;
} MFTEntry;

MFTAttr read_attribute(const std::unique_ptr<Reader>&);
MFTEntry read_mft_entry(const std::unique_ptr<Reader>&, uint64_t);
std::vector<bool> get_entries_status(uint64_t, uint64_t);
std::vector<MFTEntry> read_entries(const std::unique_ptr<Reader>&, uint64_t);

#endif
