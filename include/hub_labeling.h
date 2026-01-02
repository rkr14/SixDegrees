#pragma once
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "csr_graph.h"

namespace wikisolver {

class HubLabeling {
public:
    static constexpr int MAX_HUB_BFS_DEPTH = 2;
    static constexpr int NUM_HUBS          = 500;

    HubLabeling() = default;

    /// Select top hubs by combined degree and run bounded BFS from each.
    void precompute(const CSRGraph& forward, const CSRGraph& reverse);

    /// Try to find a hub-mediated shortest path.
    /// Returns (hub_id, total_distance) or nullopt.
    std::optional<std::pair<uint32_t, int32_t>>
    try_shortcircuit(uint32_t source, uint32_t target) const;

    bool                           is_hub(uint32_t node) const;
    size_t                         num_hubs()            const;
    const std::vector<uint32_t>&   hub_ids()             const;

private:
    /// Top hub node IDs sorted by combined degree (descending).
    std::vector<uint32_t> hub_ids_;

    /// O(1) hub membership check.
    std::unordered_set<uint32_t> hub_set_;

    /// forward_labels_[hub_local_idx][node] = distance from hub → node.
    std::vector<std::unordered_map<uint32_t, int16_t>> forward_labels_;

    /// backward_labels_[hub_local_idx][node] = distance from node → hub.
    std::vector<std::unordered_map<uint32_t, int16_t>> backward_labels_;

    /// Global hub node ID → local 0-based index.
    std::unordered_map<uint32_t, uint32_t> hub_id_to_idx_;
};

} // namespace wikisolver
