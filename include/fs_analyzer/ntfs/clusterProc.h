#ifndef CLUSTER_PROC_H
#define CLUSTER_PROC_H

#include "ntfs_structures.h"
#include "../core/read.h"
#include "../core/context.h"

#define CLUSTERS_X_CHUNK 1024

ClusterStatus analyze_clusters(FileSystemContext&, uint64_t);
std::string get_cluster_raw(FileSystemContext&, uint64_t);

#endif
