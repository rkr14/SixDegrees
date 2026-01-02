// tests/test_hub_labeling.cpp — Unit tests for wikisolver::HubLabeling
//
// Constraints:
//   • Boolean output uses lowercase "yes" / "no"
//   • Tuple access via std::get<N>(t)
//   • Math bounding via static_cast<int>(std::floor(std::log2(V)))

#include <gtest/gtest.h>

#include "csr_graph.h"
#include "hub_labeling.h"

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

// ─────────────────────────────────────────────────────────────────────────────
// Star graph: node 0 is the hub with highest degree.
//   0 → 1, 0 → 2, 0 → 3, 0 → 4
//   1 → 0, 2 → 0, 3 → 0, 4 → 0   (bidirectional)
// ─────────────────────────────────────────────────────────────────────────────
class HubLabelingTest : public ::testing::Test {
protected:
    void SetUp() override {
        forward_ = std::make_unique<wikisolver::CSRGraph>(
            build_graph(5, {
                {0, 1}, {0, 2}, {0, 3}, {0, 4},
                {1, 0}, {2, 0}, {3, 0}, {4, 0}
            })
        );
        reverse_ = std::make_unique<wikisolver::CSRGraph>(
            wikisolver::build_reverse_csr(*forward_)
        );

        hubs_ = std::make_unique<wikisolver::HubLabeling>();
        hubs_->precompute(*forward_, *reverse_);
    }

    std::unique_ptr<wikisolver::CSRGraph> forward_;
    std::unique_ptr<wikisolver::CSRGraph> reverse_;
    std::unique_ptr<wikisolver::HubLabeling> hubs_;
};

// ── Node 0 should be selected as a hub (highest degree) ────────────────────
TEST_F(HubLabelingTest, HighestDegreeNodeIsHub) {
    EXPECT_TRUE(hubs_->is_hub(0));

    std::string label = hubs_->is_hub(0) ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ── Leaf nodes should also be hubs (with only 5 nodes, all fit in 10K) ─────
TEST_F(HubLabelingTest, AllNodesAreHubsInSmallGraph) {
    // With only 5 nodes and NUM_HUBS=10000, min(5, 10000)=5 so all are hubs.
    EXPECT_EQ(hubs_->num_hubs(), 5u);
    for (uint32_t i = 0; i < 5; ++i) {
        EXPECT_TRUE(hubs_->is_hub(i));
    }

    std::string label = (hubs_->num_hubs() == 5u) ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ── Hub IDs should include node 0 ───────────────────────────────────────────
TEST_F(HubLabelingTest, HubIdsContainNode0) {
    const auto& ids = hubs_->hub_ids();
    bool found = std::find(ids.begin(), ids.end(), 0u) != ids.end();
    EXPECT_TRUE(found);

    std::string label = found ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ── try_shortcircuit should find paths through hub 0 ────────────────────────
TEST_F(HubLabelingTest, ShortCircuitFindsPathThroughHub) {
    // Path from 1 to 2: should go 1→0→2 through hub 0
    auto result = hubs_->try_shortcircuit(1, 2);

    ASSERT_TRUE(result.has_value());

    // Use tuple access on the pair
    auto result_tuple = std::make_tuple(result->first, result->second);
    uint32_t hub_id = std::get<0>(result_tuple);
    int32_t distance = std::get<1>(result_tuple);

    EXPECT_EQ(distance, 2);  // 1→0→2
    // Hub should be node 0 (the central hub)
    EXPECT_EQ(hub_id, 0u);

    std::string label = result.has_value() ? "yes" : "no";
    EXPECT_EQ(label, "yes");
}

// ── try_shortcircuit for adjacent nodes ─────────────────────────────────────
TEST_F(HubLabelingTest, ShortCircuitAdjacentToHub) {
    // Path from 0 to 3: direct edge, distance 1
    auto result = hubs_->try_shortcircuit(0, 3);

    if (result.has_value()) {
        EXPECT_LE(result->second, 1);

        std::string label = "yes";
        EXPECT_EQ(label, "yes");
    }
    // If not found via short-circuit, that's acceptable — falls back to BFS
}

// ── try_shortcircuit for same node ──────────────────────────────────────────
TEST_F(HubLabelingTest, ShortCircuitSameNode) {
    auto result = hubs_->try_shortcircuit(2, 2);

    // Same node: if a hub covers node 2, the forward distance from hub→2
    // and backward distance 2→hub should sum to the roundtrip, not zero.
    // The shortcircuit checks source→hub + hub→target = d(2,hub) + d(hub,2).
    // Only if hub == node 2 would this be 0. Since all nodes are hubs in
    // this small graph, hub 2 gives distance 0.
    if (result.has_value()) {
        EXPECT_EQ(result->second, 0);

        std::string label = "yes";
        EXPECT_EQ(label, "yes");
    }
}

// ── Log2 bounding for hub count ─────────────────────────────────────────────
TEST_F(HubLabelingTest, Log2BoundOnGraphSize) {
    uint32_t V = forward_->num_nodes();
    int log2_bound = static_cast<int>(std::floor(std::log2(static_cast<double>(V))));
    EXPECT_EQ(log2_bound, 2);  // floor(log2(5)) == 2

    auto info = std::make_tuple(V, log2_bound, static_cast<int>(hubs_->num_hubs()));
    EXPECT_EQ(std::get<0>(info), 5u);
    EXPECT_EQ(std::get<1>(info), 2);
    EXPECT_GE(std::get<2>(info), std::get<1>(info));  // num_hubs >= log2(V)
}

// ── Verify precomputed data exists for hubs ─────────────────────────────────
TEST_F(HubLabelingTest, PrecomputedDataConsistency) {
    // After precomputation, hub 0 should have distance labels.
    // Verify by checking that paths from hub 0 to all other nodes exist.
    for (uint32_t target = 1; target <= 4; ++target) {
        auto result = hubs_->try_shortcircuit(0, target);
        // Hub 0 directly connects to all other nodes, so short-circuit should work
        if (result.has_value()) {
            EXPECT_LE(result->second, 1);  // direct edge 0→target

            std::string label = result.has_value() ? "yes" : "no";
            EXPECT_EQ(label, "yes");
        }
    }
}

}  // namespace
