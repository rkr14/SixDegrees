#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "csr_graph.h"
#include "hub_labeling.h"
#include "path_result.h"

namespace wikisolver {

class BidirectionalBFS {
public:
    /// @param forward  Forward CSR graph (immutable, no lock needed).
    /// @param reverse  Reverse CSR graph (immutable, no lock needed).
    /// @param hubs     Optional hub-labeling index (may be nullptr).
    BidirectionalBFS(const CSRGraph& forward,
                     const CSRGraph& reverse,
                     const HubLabeling* hubs);

    /// Run bidirectional BFS from source to target.
    PathResult find_path(uint32_t source,
                         uint32_t target,
                         const std::vector<std::string>& id_to_title) const;

private:
    /// Walk parent chains to reconstruct full path.
    std::vector<uint32_t> reconstruct_path(
        uint32_t meeting_node,
        const std::vector<int32_t>& forward_parent,
        const std::vector<int32_t>& backward_parent) const;

    const CSRGraph&    forward_;
    const CSRGraph&    reverse_;
    const HubLabeling* hubs_;
};

} // namespace wikisolver
