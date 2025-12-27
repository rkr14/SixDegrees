#pragma once
#include <cstdint>
#include <memory>

namespace wikisolver {

class CSRGraph {
public:
    /// Construct from pre-built CSR arrays. Takes ownership.
    CSRGraph(uint32_t num_nodes,
             uint64_t num_edges,
             std::unique_ptr<uint32_t[]> row_ptr,
             std::unique_ptr<uint32_t[]> col_idx);

    // Move semantics only — CSR is immutable after construction.
    CSRGraph(CSRGraph&& other) noexcept;
    CSRGraph& operator=(CSRGraph&& other) noexcept;
    CSRGraph(const CSRGraph&) = delete;
    CSRGraph& operator=(const CSRGraph&) = delete;

    ~CSRGraph() = default;

    // ── Accessors ────────────────────────────────────────────────
    uint32_t        num_nodes()                     const noexcept;
    uint64_t        num_edges()                     const noexcept;
    uint32_t        out_degree(uint32_t node)       const noexcept;
    const uint32_t* neighbors_begin(uint32_t node)  const noexcept;
    const uint32_t* neighbors_end(uint32_t node)    const noexcept;
    const uint32_t* row_ptr()                       const noexcept;
    const uint32_t* col_idx()                       const noexcept;

private:
    std::unique_ptr<uint32_t[]> row_ptr_;
    std::unique_ptr<uint32_t[]> col_idx_;
    uint32_t num_nodes_;
    uint64_t num_edges_;
};

/// Transpose the graph using counting-sort to produce the reverse CSR.
CSRGraph build_reverse_csr(const CSRGraph& forward);

} // namespace wikisolver
