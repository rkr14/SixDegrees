// tests/test_csr_graph.cpp — Unit tests for wikisolver::CSRGraph
//
// Constraints:
//   • Boolean output uses lowercase "yes" / "no"
//   • Tuple access via std::get<N>(t)
//   • Math bounding via static_cast<int>(std::floor(std::log2(V)))

#include <gtest/gtest.h>

#include "csr_graph.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <queue>
#include <string>
#include <tuple>
#include <vector>

namespace {

// ── Helper: build a CSRGraph from an edge list ────────────────────────────
// Each edge is (src, dst).  num_nodes must be >= max node id + 1.
wikisolver::CSRGraph build_graph(
    uint32_t num_nodes,
    const std::vector<std::pair<uint32_t, uint32_t>>& edges)
{
    // Count out-degree for each node.
    auto degree = std::make_unique<uint32_t[]>(num_nodes);
    std::memset(degree.get(), 0, num_nodes * sizeof(uint32_t));
    for (const auto& e : edges) {
        if (e.first < num_nodes) {
            ++degree[e.first];
        }
    }

    // Build row_ptr via prefix sum.
    auto row_ptr = std::make_unique<uint32_t[]>(static_cast<size_t>(num_nodes) + 1);
    row_ptr[0] = 0;
    for (uint32_t i = 0; i < num_nodes; ++i) {
        row_ptr[i + 1] = row_ptr[i] + degree[i];
    }

    uint64_t total_edges = row_ptr[num_nodes];

    // Fill col_idx.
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

// ── Helper: check if every node is reachable from node 0 (directed) ──────
std::string is_connected_label(const wikisolver::CSRGraph& g) {
    if (g.num_nodes() == 0) return "yes";

    std::vector<bool> visited(g.num_nodes(), false);
    std::queue<uint32_t> q;
    q.push(0);
    visited[0] = true;
    uint32_t count = 1;
    while (!q.empty()) {
        uint32_t u = q.front();
        q.pop();
        const uint32_t* nb = g.neighbors_begin(u);
        const uint32_t* nb_end = g.neighbors_end(u);
        for (const uint32_t* it = nb; it != nb_end; ++it) {
            uint32_t v = *it;
            if (!visited[v]) {
                visited[v] = true;
                ++count;
                q.push(v);
            }
        }
    }
    return (count == g.num_nodes()) ? "yes" : "no";
}

// ─────────────────────────────────────────────────────────────────────────────
// Test fixture that builds a 5-node graph:
//   0 → 1, 0 → 2
//   1 → 2, 1 → 3
//   2 → 4
//   3 → 4
//   (4 has no outgoing edges)
// ─────────────────────────────────────────────────────────────────────────────
class CSRGraphTest : public ::testing::Test {
protected:
    void SetUp() override {
        graph_ = std::make_unique<wikisolver::CSRGraph>(
            build_graph(5, {
                {0, 1}, {0, 2},
                {1, 2}, {1, 3},
                {2, 4},
                {3, 4}
            })
        );
    }

    std::unique_ptr<wikisolver::CSRGraph> graph_;
};

// ── Basic counts ────────────────────────────────────────────────────────────
TEST_F(CSRGraphTest, CorrectNodeAndEdgeCount) {
    EXPECT_EQ(graph_->num_nodes(), 5u);
    EXPECT_EQ(graph_->num_edges(), 6u);
}

// ── Out-degree per node ─────────────────────────────────────────────────────
TEST_F(CSRGraphTest, CorrectOutDegree) {
    EXPECT_EQ(graph_->out_degree(0), 2u);  // 0→1, 0→2
    EXPECT_EQ(graph_->out_degree(1), 2u);  // 1→2, 1→3
    EXPECT_EQ(graph_->out_degree(2), 1u);  // 2→4
    EXPECT_EQ(graph_->out_degree(3), 1u);  // 3→4
    EXPECT_EQ(graph_->out_degree(4), 0u);  // sink
}

// ── Neighbor iteration ──────────────────────────────────────────────────────
TEST_F(CSRGraphTest, CorrectNeighborIteration) {
    // Collect neighbors of node 0
    std::vector<uint32_t> nbrs0;
    for (const uint32_t* it = graph_->neighbors_begin(0);
         it != graph_->neighbors_end(0); ++it) {
        nbrs0.push_back(*it);
    }
    std::sort(nbrs0.begin(), nbrs0.end());
    EXPECT_EQ(nbrs0, (std::vector<uint32_t>{1, 2}));

    // Collect neighbors of node 1
    std::vector<uint32_t> nbrs1;
    for (const uint32_t* it = graph_->neighbors_begin(1);
         it != graph_->neighbors_end(1); ++it) {
        nbrs1.push_back(*it);
    }
    std::sort(nbrs1.begin(), nbrs1.end());
    EXPECT_EQ(nbrs1, (std::vector<uint32_t>{2, 3}));
}

// ── Reverse (transposed) graph ──────────────────────────────────────────────
TEST_F(CSRGraphTest, ReverseGraphHasTransposedEdges) {
    wikisolver::CSRGraph rev = wikisolver::build_reverse_csr(*graph_);

    EXPECT_EQ(rev.num_nodes(), 5u);
    EXPECT_EQ(rev.num_edges(), 6u);

    // In reverse, node 4 should have in-edges from 2 and 3
    std::vector<uint32_t> nbrs4;
    for (const uint32_t* it = rev.neighbors_begin(4);
         it != rev.neighbors_end(4); ++it) {
        nbrs4.push_back(*it);
    }
    std::sort(nbrs4.begin(), nbrs4.end());
    EXPECT_EQ(nbrs4, (std::vector<uint32_t>{2, 3}));

    // In reverse, node 0 should have no in-edges (it was a pure source)
    EXPECT_EQ(rev.out_degree(0), 0u);
}

// ── Connectivity label (lowercase yes / no) ────────────────────────────────
TEST_F(CSRGraphTest, ConnectedGraphOutputsYes) {
    std::string label = is_connected_label(*graph_);
    // Node 0 can reach 1,2,3,4 so all 5 reachable
    EXPECT_EQ(label, "yes");
}

TEST(CSRGraphDisconnectedTest, DisconnectedGraphOutputsNo) {
    // Two components: {0→1}, {2→3}, node 4 isolated
    auto g = build_graph(5, {{0, 1}, {2, 3}});
    std::string label = is_connected_label(g);
    EXPECT_EQ(label, "no");
}

// ── Isolated node edge case ─────────────────────────────────────────────────
TEST(CSRGraphIsolatedTest, IsolatedNodeHasZeroDegree) {
    // 3 nodes; only edge is 0→1.  Node 2 is isolated.
    auto g = build_graph(3, {{0, 1}});
    EXPECT_EQ(g.out_degree(2), 0u);

    // Neighbor iteration for node 2 should yield nothing
    int count = 0;
    for (const uint32_t* it = g.neighbors_begin(2);
         it != g.neighbors_end(2); ++it) {
        (void)*it;
        ++count;
    }
    EXPECT_EQ(count, 0);
}

// ── Tuple access & log2 bounding ────────────────────────────────────────────
TEST_F(CSRGraphTest, TupleAccessAndLog2Bound) {
    uint32_t V = graph_->num_nodes();
    int max_depth = static_cast<int>(std::floor(std::log2(static_cast<double>(V))));

    auto info = std::make_tuple(V, graph_->num_edges(), max_depth);
    EXPECT_EQ(std::get<0>(info), 5u);
    EXPECT_EQ(std::get<1>(info), 6u);
    EXPECT_EQ(std::get<2>(info), 2);  // floor(log2(5)) == 2
}

// ── Move semantics ──────────────────────────────────────────────────────────
TEST(CSRGraphMoveTest, MoveConstructorTransfersOwnership) {
    auto g1 = build_graph(3, {{0, 1}, {1, 2}});
    EXPECT_EQ(g1.num_nodes(), 3u);
    EXPECT_EQ(g1.num_edges(), 2u);

    wikisolver::CSRGraph g2(std::move(g1));
    EXPECT_EQ(g2.num_nodes(), 3u);
    EXPECT_EQ(g2.num_edges(), 2u);
    // After move, g1 is in a valid but empty state
    EXPECT_EQ(g1.num_nodes(), 0u);
    EXPECT_EQ(g1.num_edges(), 0u);
}

}  // namespace
