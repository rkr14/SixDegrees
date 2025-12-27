#include "csr_graph.h"
#include <algorithm>
#include <cstring>

namespace wikisolver {

// ── Constructor ──────────────────────────────────────────────────
CSRGraph::CSRGraph(uint32_t num_nodes,
                   uint64_t num_edges,
                   std::unique_ptr<uint32_t[]> row_ptr,
                   std::unique_ptr<uint32_t[]> col_idx)
    : row_ptr_(std::move(row_ptr)),
      col_idx_(std::move(col_idx)),
      num_nodes_(num_nodes),
      num_edges_(num_edges)
{}

// ── Move constructor ─────────────────────────────────────────────
CSRGraph::CSRGraph(CSRGraph&& other) noexcept
    : row_ptr_(std::move(other.row_ptr_)),
      col_idx_(std::move(other.col_idx_)),
      num_nodes_(other.num_nodes_),
      num_edges_(other.num_edges_)
{
    other.num_nodes_ = 0;
    other.num_edges_ = 0;
}

// ── Move assignment ──────────────────────────────────────────────
CSRGraph& CSRGraph::operator=(CSRGraph&& other) noexcept {
    if (this != &other) {
        row_ptr_   = std::move(other.row_ptr_);
        col_idx_   = std::move(other.col_idx_);
        num_nodes_ = other.num_nodes_;
        num_edges_ = other.num_edges_;
        other.num_nodes_ = 0;
        other.num_edges_ = 0;
    }
    return *this;
}

// ── Accessors ────────────────────────────────────────────────────
uint32_t        CSRGraph::num_nodes()                    const noexcept { return num_nodes_; }
uint64_t        CSRGraph::num_edges()                    const noexcept { return num_edges_; }
uint32_t        CSRGraph::out_degree(uint32_t node)      const noexcept { return row_ptr_[node + 1] - row_ptr_[node]; }
const uint32_t* CSRGraph::neighbors_begin(uint32_t node) const noexcept { return col_idx_.get() + row_ptr_[node]; }
const uint32_t* CSRGraph::neighbors_end(uint32_t node)   const noexcept { return col_idx_.get() + row_ptr_[node + 1]; }
const uint32_t* CSRGraph::row_ptr()                      const noexcept { return row_ptr_.get(); }
const uint32_t* CSRGraph::col_idx()                      const noexcept { return col_idx_.get(); }

// ── Reverse CSR via counting sort ────────────────────────────────
CSRGraph build_reverse_csr(const CSRGraph& forward) {
    const uint32_t V = forward.num_nodes();
    const uint64_t E = forward.num_edges();

    // Step 1: count in-degree of each node.
    auto rev_row_ptr = std::make_unique<uint32_t[]>(static_cast<size_t>(V) + 1);
    std::memset(rev_row_ptr.get(), 0, (static_cast<size_t>(V) + 1) * sizeof(uint32_t));

    const uint32_t* fwd_col = forward.col_idx();
    for (uint64_t i = 0; i < E; ++i) {
        ++rev_row_ptr[fwd_col[i] + 1]; // count into slot [dest+1]
    }

    // Step 2: prefix sum to build row_ptr.
    for (uint32_t i = 1; i <= V; ++i) {
        rev_row_ptr[i] += rev_row_ptr[i - 1];
    }

    // Step 3: fill reverse col_idx.
    auto rev_col_idx = std::make_unique<uint32_t[]>(static_cast<size_t>(E));
    // Position array tracks current write offset per destination row.
    auto pos = std::make_unique<uint32_t[]>(static_cast<size_t>(V));
    std::memcpy(pos.get(), rev_row_ptr.get(), static_cast<size_t>(V) * sizeof(uint32_t));

    const uint32_t* fwd_row = forward.row_ptr();
    for (uint32_t src = 0; src < V; ++src) {
        for (uint32_t off = fwd_row[src]; off < fwd_row[src + 1]; ++off) {
            uint32_t dst = fwd_col[off];
            rev_col_idx[pos[dst]++] = src;
        }
    }

    return CSRGraph(V, E, std::move(rev_row_ptr), std::move(rev_col_idx));
}

} // namespace wikisolver
