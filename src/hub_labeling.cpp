#include "hub_labeling.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numeric>
#include <queue>

namespace wikisolver {

// ── precompute ───────────────────────────────────────────────────
void HubLabeling::precompute(const CSRGraph& forward, const CSRGraph& reverse) {
    const uint32_t V = forward.num_nodes();

    // ---------- 1. Compute combined degree for every node ----------
    std::vector<uint32_t> combined_degree(V);
    for (uint32_t i = 0; i < V; ++i) {
        combined_degree[i] = forward.out_degree(i) + reverse.out_degree(i);
    }

    // ---------- 2. Select top NUM_HUBS by combined degree ----------
    const int actual_hubs = std::min(static_cast<int>(V), NUM_HUBS);

    // Build index array and nth_element for partial sort.
    std::vector<uint32_t> indices(V);
    std::iota(indices.begin(), indices.end(), 0u);

    if (actual_hubs < static_cast<int>(V)) {
        std::nth_element(indices.begin(),
                         indices.begin() + actual_hubs,
                         indices.end(),
                         [&](uint32_t a, uint32_t b) {
                             return combined_degree[a] > combined_degree[b];
                         });
    }

    hub_ids_.assign(indices.begin(), indices.begin() + actual_hubs);
    // Sort descending by degree for deterministic ordering.
    std::sort(hub_ids_.begin(), hub_ids_.end(),
              [&](uint32_t a, uint32_t b) {
                  return combined_degree[a] > combined_degree[b];
              });

    hub_set_.clear();
    hub_set_.insert(hub_ids_.begin(), hub_ids_.end());

    hub_id_to_idx_.clear();
    for (uint32_t idx = 0; idx < static_cast<uint32_t>(actual_hubs); ++idx) {
        hub_id_to_idx_[hub_ids_[idx]] = idx;
    }

    // ---------- 3. BFS from each hub (bounded depth) ----------
    // Dynamic depth bound using log2, but we cap to MAX_HUB_BFS_DEPTH.
    const int log_depth = (V > 1)
        ? static_cast<int>(std::floor(std::log2(static_cast<double>(V))))
        : 1;
    const int bfs_depth = std::min(MAX_HUB_BFS_DEPTH, log_depth);

    forward_labels_.resize(actual_hubs);
    backward_labels_.resize(actual_hubs);

    auto bounded_bfs = [&](const CSRGraph& graph, uint32_t start, int max_depth,
                           std::unordered_map<uint32_t, int16_t>& labels) {
        labels.clear();
        labels[start] = 0;
        std::queue<uint32_t> q;
        q.push(start);

        int current_depth = 0;
        while (!q.empty() && current_depth < max_depth) {
            int level_size = static_cast<int>(q.size());
            for (int i = 0; i < level_size; ++i) {
                uint32_t node = q.front();
                q.pop();
                const uint32_t* nb_begin = graph.neighbors_begin(node);
                const uint32_t* nb_end   = graph.neighbors_end(node);
                for (const uint32_t* it = nb_begin; it != nb_end; ++it) {
                    uint32_t neighbor = *it;
                    if (labels.find(neighbor) == labels.end()) {
                        labels[neighbor] = static_cast<int16_t>(current_depth + 1);
                        q.push(neighbor);
                    }
                }
            }
            ++current_depth;
        }
    };

    std::cout << "[HubLabeling] Precomputing " << actual_hubs << " hubs (BFS depth="
              << bfs_depth << ") ..." << std::endl;

    for (int h = 0; h < actual_hubs; ++h) {
        uint32_t hub_node = hub_ids_[h];

        // Forward BFS: distances from hub → reachable nodes.
        bounded_bfs(forward, hub_node, bfs_depth, forward_labels_[h]);

        // Backward BFS: run BFS on reverse graph from hub.
        // backward_labels_[h][node] = distance from node → hub in forward graph.
        bounded_bfs(reverse, hub_node, bfs_depth, backward_labels_[h]);

        if ((h + 1) % 100 == 0 || h == actual_hubs - 1) {
            std::cout << "[HubLabeling]   " << (h + 1) << " / " << actual_hubs
                      << " hubs done." << std::endl;
        }
    }

    std::cout << "[HubLabeling] Precomputation complete." << std::endl;
}

// ── try_shortcircuit ─────────────────────────────────────────────
std::optional<std::pair<uint32_t, int32_t>>
HubLabeling::try_shortcircuit(uint32_t source, uint32_t target) const {
    // For path source → hub → target we need:
    //   d(source, hub)  = backward_labels_[h][source]   (reverse BFS found source reachable from hub in reverse = source can reach hub)
    //   d(hub, target)  = forward_labels_[h][target]     (forward BFS from hub reached target)
    // Total = d(source, hub) + d(hub, target)

    std::optional<std::pair<uint32_t, int32_t>> best;

    for (size_t h = 0; h < hub_ids_.size(); ++h) {
        // Check source → hub distance.
        auto src_it = backward_labels_[h].find(source);
        if (src_it == backward_labels_[h].end()) continue;

        // Check hub → target distance.
        auto tgt_it = forward_labels_[h].find(target);
        if (tgt_it == forward_labels_[h].end()) continue;

        int32_t dist = static_cast<int32_t>(src_it->second) +
                       static_cast<int32_t>(tgt_it->second);

        if (!best.has_value() || dist < best->second) {
            best = std::make_pair(hub_ids_[h], dist);
        }
    }
    return best;
}

// ── trivial accessors ────────────────────────────────────────────
bool HubLabeling::is_hub(uint32_t node) const {
    return hub_set_.count(node) > 0;
}

size_t HubLabeling::num_hubs() const {
    return hub_ids_.size();
}

const std::vector<uint32_t>& HubLabeling::hub_ids() const {
    return hub_ids_;
}

} // namespace wikisolver
