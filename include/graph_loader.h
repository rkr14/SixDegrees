#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "csr_graph.h"

namespace wikisolver {

class GraphLoader {
public:
    struct LoadResult {
        std::unique_ptr<CSRGraph> forward;
        std::unique_ptr<CSRGraph> reverse;
        std::unordered_map<std::string, uint32_t> title_to_id;
        std::vector<std::string> id_to_title;
    };

    /// Load graph from TSV files and build forward + reverse CSR.
    /// @param edge_file   One line per edge: "source_id\\ttarget_id"
    /// @param title_file  One line per page:  "page_id\\ttitle"
    static LoadResult load_tsv(const std::string& edge_file,
                               const std::string& title_file);
};

} // namespace wikisolver
