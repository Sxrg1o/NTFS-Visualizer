#pragma once

#include <cstdint>
#include <vector>

constexpr uint64_t CLUSTERS_X_CHUNK = 1024;

// Allocation state of a range of clusters, shared by every file system module
// (the cluster map of the GUI draws it)
struct ClusterStatus {
    enum Type {
        FREE = 0,
        USED = 1,
        BAD = 2
    };
    uint64_t start_cluster = 0;
    std::vector<Type> clusters;
};
