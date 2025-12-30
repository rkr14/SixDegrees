#include "bidirectional_bfs.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>
#include <tuple>

namespace wikisolver {

BidirectionalBFS::BidirectionalBFS(const CSRGraph& forward,
                                   const CSRGraph& reverse,
                                   const HubLabeling* hubs)
    : forward_(forward), reverse_(reverse), hubs_(hubs)
{}

// ── reconstruct_path ─────────────────────────────────────────────
std::vector<uint32_t> BidirectionalBFS::reconstruct_path(
    uint32_t meeting_node,
    const std::vector<int32_t>& forward_parent,
    const std::vector<int32_t>& backward_parent) const
{
    // Walk from meeting_node back to source via forward_parent.
    std::vector<uint32_t> first_half;
    {
        uint32_t cur = meeting_node;
        while (static_cast<int32_t>(cur) != forward_parent[cur]) {
            first_half.push_back(cur);
            cur = static_cast<uint32_t>(forward_parent[cur]);
        }
        first_half.push_back(cur); // source itself
    }
    std::reverse(first_half.begin(), first_half.end());

    // Walk from meeting_node forward to target via backward_parent.
    // Skip meeting_node (already in first_half).
    {
        uint32_t cur = meeting_node;
        while (static_cast<int32_t>(cur) != backward_parent[cur]) {
            cur = static_cast<uint32_t>(backward_parent[cur]);
            first_half.push_back(cur);
        }
    }

    return first_half;
}

// ── find_path ────────────────────────────────────────────────────
PathResult BidirectionalBFS::find_path(
    uint32_t source,
    uint32_t target,
    const std::vector<std::string>& id_to_title) const
{
    using Clock = std::chrono::high_resolution_clock;
    auto t0 = Clock::now();

    PathResult result;
    const uint32_t V = forward_.num_nodes();

    // ── Trivial case ─────────────────────────────────────────────
    if (source == target) {
        result.found    = true;
        result.distance = 0;
        result.path_ids = {source};
        if (source < id_to_title.size()) {
            result.path_titles = {id_to_title[source]};
        }
        auto t1 = Clock::now();
        result.computation_time_ms =
            std::chrono::duration<double, std::milli>(t1 - t0).count();
        return result;
    }

    // ── Max depth limit ──────────────────────────────────────────
    int max_depth = 20;

    // ── BFS state ────────────────────────────────────────────────
    // Using tuples: {node_id, parent, depth}
    // Access ONLY via std::get<0>(), std::get<1>(), std::get<2>().
    using BFSEntry = std::tuple<uint32_t, int32_t, uint8_t>;

    std::vector<int32_t> forward_parent(V, -1);
    std::vector<int32_t> backward_parent(V, -1);
    forward_parent[source] = static_cast<int32_t>(source);
    backward_parent[target] = static_cast<int32_t>(target);

    std::queue<BFSEntry> forward_queue;
    std::queue<BFSEntry> backward_queue;
    forward_queue.push(BFSEntry{source, static_cast<int32_t>(source), 0});
    backward_queue.push(BFSEntry{target, static_cast<int32_t>(target), 0});

    bool found = false;
    uint32_t meeting_node = 0;

    while (!forward_queue.empty() && !backward_queue.empty()) {
        // Check depth — peek front of both queues.
        uint8_t fwd_depth = std::get<2>(forward_queue.front());
        uint8_t bwd_depth = std::get<2>(backward_queue.front());

        if (static_cast<int>(fwd_depth) + static_cast<int>(bwd_depth) >= max_depth) {
            break; // exceeded depth limit
        }

        // Expand the SMALLER frontier.
        bool expand_forward = (forward_queue.size() <= backward_queue.size());

        if (expand_forward) {
            // Expand all nodes at the current forward depth level.
            int level_size = 0;
            uint8_t current_depth = std::get<2>(forward_queue.front());
            // Count entries at current depth.
            // We process one level at a time.
            std::queue<BFSEntry> next_level;
            while (!forward_queue.empty()) {
                auto& entry = forward_queue.front();
                if (std::get<2>(entry) != current_depth) {
                    break; // next level starts
                }
                uint32_t node   = std::get<0>(entry);
                forward_queue.pop();

                const uint32_t* nb_begin = forward_.neighbors_begin(node);
                const uint32_t* nb_end   = forward_.neighbors_end(node);
                for (const uint32_t* it = nb_begin; it != nb_end; ++it) {
                    uint32_t neighbor = *it;
                    if (neighbor >= V) continue; // safety guard
                    if (forward_parent[neighbor] == -1) {
                        forward_parent[neighbor] = static_cast<int32_t>(node);
                        forward_queue.push(BFSEntry{neighbor, static_cast<int32_t>(node),
                                                    static_cast<uint8_t>(current_depth + 1)});

                        // Check if backward search already reached this node.
                        if (backward_parent[neighbor] != -1) {
                            found = true;
                            meeting_node = neighbor;
                            goto done;
                        }
                    }
                }
                ++level_size;
            }
        } else {
            // Expand all nodes at the current backward depth level.
            uint8_t current_depth = std::get<2>(backward_queue.front());
            while (!backward_queue.empty()) {
                auto& entry = backward_queue.front();
                if (std::get<2>(entry) != current_depth) {
                    break;
                }
                uint32_t node = std::get<0>(entry);
                backward_queue.pop();

                // Backward expansion uses the reverse graph.
                const uint32_t* nb_begin = reverse_.neighbors_begin(node);
                const uint32_t* nb_end   = reverse_.neighbors_end(node);
                for (const uint32_t* it = nb_begin; it != nb_end; ++it) {
                    uint32_t neighbor = *it;
                    if (neighbor >= V) continue;
                    if (backward_parent[neighbor] == -1) {
                        backward_parent[neighbor] = static_cast<int32_t>(node);
                        backward_queue.push(BFSEntry{neighbor, static_cast<int32_t>(node),
                                                     static_cast<uint8_t>(current_depth + 1)});

                        if (forward_parent[neighbor] != -1) {
                            found = true;
                            meeting_node = neighbor;
                            goto done;
                        }
                    }
                }
            }
        }
    }

done:
    if (found) {
        result.found    = true;
        result.path_ids = reconstruct_path(meeting_node, forward_parent, backward_parent);
        result.distance = static_cast<int32_t>(result.path_ids.size()) - 1;
        result.path_titles.reserve(result.path_ids.size());
        for (uint32_t id : result.path_ids) {
            if (id < id_to_title.size()) {
                result.path_titles.push_back(id_to_title[id]);
            } else {
                result.path_titles.push_back("[unknown:" + std::to_string(id) + "]");
            }
        }
    }

    auto t1 = Clock::now();
    result.computation_time_ms =
        std::chrono::duration<double, std::milli>(t1 - t0).count();
    return result;
}

} // namespace wikisolver
