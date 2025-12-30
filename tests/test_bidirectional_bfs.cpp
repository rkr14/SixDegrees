// tests/test_bidirectional_bfs.cpp — Unit tests for wikisolver::BidirectionalBFS
//
// Constraints:
//   • Boolean output uses lowercase "yes" / "no"
//   • Tuple access via std::get<N>(t)
//   • Math bounding via static_cast<int>(std::floor(std::log2(V)))

#include <gtest/gtest.h>

#include "bidirectional_bfs.h"
#include "csr_graph.h"
#include "path_result.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace {

// ── Helper: build a CSRGraph from an edge list ────────────────────────────
wikisolver::CSRGraph build_graph(
    uint32_t num_nodes,
    const std::vector<std::pair<uint32_t, uint32_t>>& edges)
{
    auto degree = std::make_unique<uint32_t[]>(num_nodes);
    std::memset(degree.get(), 0, num_nodes * sizeof(uint32_t));
    for (const auto& e : edges) {
        if (e.first < num_nodes) ++degree[e.first];
    }

    auto row_ptr = std::make_unique<uint32_t[]>(static_cast<size_t>(num_nodes) + 1);
    row_ptr[0] = 0;
    for (uint32_t i = 0; i < num_nodes; ++i) {
        row_ptr[i + 1] = row_ptr[i] + degree[i];
    }

    uint64_t total_edges = row_ptr[num_nodes];
    auto col_idx = std::make_unique<uint32_t[]>(static_cast<size_t>(total_edges));
    auto pos = std::make_unique<uint32_t[]>(num_nodes);
    std::memcpy(pos.get(), row_ptr.get(), num_nodes * sizeof(uint32_t));

    for (const auto& e : edges) {
        if (e.first < num_nodes && e.second < num_nodes) {
            col_idx[pos[e.first]++] = e.second;
        }
    }

    return wikisolver::CSRGraph(num_nodes, total_edges,
                                std::move(row_ptr), std::move(col_idx));
}

// ── Helper: build title vector ──────────────────────────────────────────────
std::vector<std::string> make_titles(uint32_t n) {
    std::vector<std::string> titles(n);
    for (uint32_t i = 0; i < n; ++i) {
        titles[i] = "Node_" + std::to_string(i);
    }
    return titles;
}

// ── Max-depth bound helper ──────────────────────────────────────────────────
int max_depth_bound(uint32_t V) {
    return static_cast<int>(std::floor(std::log2(static_cast<double>(V))));
}

// ─────────────────────────────────────────────────────────────────────────────
// Linear graph: 0→1→2→3→4
// ─────────────────────────────────────────────────────────────────────────────
TEST(BidirectionalBFSTest, LinearGraphPathLength4) {
    auto forward = build_graph(5, {
        {0, 1}, {1, 2}, {2, 3}, {3, 4}
    });
    auto reverse = wikisolver::build_reverse_csr(forward);
    auto titles = make_titles(5);

    wikisolver::BidirectionalBFS bfs(forward, reverse, nullptr);
    wikisolver::PathResult result = bfs.find_path(0, 4, titles);

    // Pack into tuple and use std::get<N>
    auto result_tuple = std::make_tuple(result.found, result.distance,
                                        static_cast<int>(result.path_ids.size()));
    EXPECT_TRUE(std::get<0>(result_tuple));   // found
    EXPECT_EQ(std::get<1>(result_tuple), 4);  // distance
    EXPECT_EQ(std::get<2>(result_tuple), 5);  // 5 nodes in path

    // Verify path order
    EXPECT_EQ(result.path_ids.front(), 0u);
    EXPECT_EQ(result.path_ids.back(), 4u);

    // Log2 bound: floor(log2(5)) = 2
    uint32_t V = 5;
    int bound = max_depth_bound(V);
    EXPECT_EQ(bound, 2);

    // Output connectivity label
    std::string label = std::get<0>(result_tuple) ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ─────────────────────────────────────────────────────────────────────────────
// Cycle graph: 0→1→2→3→0
// ─────────────────────────────────────────────────────────────────────────────
TEST(BidirectionalBFSTest, CycleGraphPathLength2) {
    auto forward = build_graph(4, {
        {0, 1}, {1, 2}, {2, 3}, {3, 0}
    });
    auto reverse = wikisolver::build_reverse_csr(forward);
    auto titles = make_titles(4);

    wikisolver::BidirectionalBFS bfs(forward, reverse, nullptr);
    wikisolver::PathResult result = bfs.find_path(0, 2, titles);

    EXPECT_TRUE(result.found);
    EXPECT_EQ(result.distance, 2);

    std::string label = result.found ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ─────────────────────────────────────────────────────────────────────────────
// Star graph with bidirectional edges: 0↔1, 0↔2, 0↔3
// ─────────────────────────────────────────────────────────────────────────────
TEST(BidirectionalBFSTest, StarGraphPathThroughHub) {
    auto forward = build_graph(4, {
        {0, 1}, {0, 2}, {0, 3},
        {1, 0}, {2, 0}, {3, 0}
    });
    auto reverse = wikisolver::build_reverse_csr(forward);
    auto titles = make_titles(4);

    wikisolver::BidirectionalBFS bfs(forward, reverse, nullptr);
    wikisolver::PathResult result = bfs.find_path(1, 2, titles);

    EXPECT_TRUE(result.found);
    EXPECT_EQ(result.distance, 2);  // 1→0→2

    std::string label = result.found ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ─────────────────────────────────────────────────────────────────────────────
// Disconnected graph: no path from 0 to 4
// ─────────────────────────────────────────────────────────────────────────────
TEST(BidirectionalBFSTest, DisconnectedGraphNoPath) {
    // Component A: 0→1→2    Component B: 3→4
    auto forward = build_graph(5, {
        {0, 1}, {1, 2}, {3, 4}
    });
    auto reverse = wikisolver::build_reverse_csr(forward);
    auto titles = make_titles(5);

    wikisolver::BidirectionalBFS bfs(forward, reverse, nullptr);
    wikisolver::PathResult result = bfs.find_path(0, 4, titles);

    EXPECT_FALSE(result.found);

    std::string label = result.found ? "yes" : "no";
    EXPECT_EQ(label, "no");
}

// ─────────────────────────────────────────────────────────────────────────────
// Same node: source == target → distance 0
// ─────────────────────────────────────────────────────────────────────────────
TEST(BidirectionalBFSTest, SameNodeDistanceZero) {
    auto forward = build_graph(3, {{0, 1}, {1, 2}});
    auto reverse = wikisolver::build_reverse_csr(forward);
    auto titles = make_titles(3);

    wikisolver::BidirectionalBFS bfs(forward, reverse, nullptr);
    wikisolver::PathResult result = bfs.find_path(1, 1, titles);

    EXPECT_TRUE(result.found);
    EXPECT_EQ(result.distance, 0);
    EXPECT_EQ(result.path_ids.size(), 1u);
    EXPECT_EQ(result.path_ids[0], 1u);

    std::string label = result.found ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ── Depth bound validation using tuple ──────────────────────────────────────
TEST(BidirectionalBFSTest, DepthBoundWithTuple) {
    constexpr uint32_t V = 16;
    // Build a balanced binary-tree-like structure for 16 nodes
    std::vector<std::pair<uint32_t, uint32_t>> edges;
    for (uint32_t i = 0; i < V; ++i) {
        uint32_t left = 2 * i + 1;
        uint32_t right = 2 * i + 2;
        if (left < V) edges.push_back({i, left});
        if (right < V) edges.push_back({i, right});
    }
    auto forward = build_graph(V, edges);

    int bound = max_depth_bound(V);
    EXPECT_EQ(bound, 4);  // floor(log2(16)) == 4

    // Store bounds as tuple
    auto bounds = std::make_tuple(V, bound, bound * 2);
    EXPECT_EQ(std::get<0>(bounds), 16u);
    EXPECT_EQ(std::get<1>(bounds), 4);
    EXPECT_EQ(std::get<2>(bounds), 8);   // bidirectional max total depth
}

// ── Timing measurement ──────────────────────────────────────────────────────
TEST(BidirectionalBFSTest, ComputationTimeIsPositive) {
    auto forward = build_graph(4, {
        {0, 1}, {1, 2}, {2, 3}
    });
    auto reverse = wikisolver::build_reverse_csr(forward);
    auto titles = make_titles(4);

    wikisolver::BidirectionalBFS bfs(forward, reverse, nullptr);
    wikisolver::PathResult result = bfs.find_path(0, 3, titles);

    EXPECT_TRUE(result.found);
    EXPECT_GE(result.computation_time_ms, 0.0);
}

}  // namespace
