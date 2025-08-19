#ifndef CLUSTER_PROC_H
#define CLUSTER_PROC_H

//#include <pybind11/pybind11.h>
#include <memory>

#include "ntfs_structures.h"
#include "../core/read.h"
#include "../core/context.h"

//namespace py = pybind11;

#define CLUSTERS_X_CHUNK 208

bool read_boot_sector(FileSystemContext&);
//py::dict boot_sector_dict(FileSystemContext&);
std::string boot_sector_hex(FileSystemContext&);
ClusterStatus analyze_clusters(FileSystemContext&, uint64_t);
std::string get_cluster_raw(FileSystemContext&, uint64_t);

#endif
