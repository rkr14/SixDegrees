#pragma once
#include <vector>
#include <string>
#include <cstdint>

namespace wikisolver {

struct PathResult {
    bool found = false;
    std::vector<uint32_t> path_ids;       // node IDs source→target
    std::vector<std::string> path_titles; // human-readable titles
    int32_t distance = -1;
    double computation_time_ms = 0.0;
};

} // namespace wikisolver
