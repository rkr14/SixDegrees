#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "bidirectional_bfs.h"
#include "csr_graph.h"
#include "graph_loader.h"
#include "hub_labeling.h"
#include "path_result.h"
#include "thread_pool.h"

namespace py = pybind11;

namespace wikisolver {

class WikiGraphEngine {
public:
    WikiGraphEngine() : loaded_(false) {}

    /// Load graph from TSV files and precompute hub labeling.
    void load(const std::string& edge_file, const std::string& title_file) {
        auto lr = GraphLoader::load_tsv(edge_file, title_file);

        forward_    = std::move(lr.forward);
        reverse_    = std::move(lr.reverse);
        title_to_id_ = std::move(lr.title_to_id);
        id_to_title_ = std::move(lr.id_to_title);

        // Precompute hub labeling.
        hubs_ = std::make_unique<HubLabeling>();
        hubs_->precompute(*forward_, *reverse_);

        // Initialize thread pool.
        pool_ = std::make_unique<ThreadPool>();

        loaded_.store(true, std::memory_order_release);
    }

    /// Find shortest path between two Wikipedia articles by title.
    py::dict find_path(const std::string& source, const std::string& target) {
        py::dict result;

        if (!loaded_.load(std::memory_order_acquire)) {
            result["found"] = false;
            result["path"]  = py::list();
            result["distance"] = -1;
            result["computation_time_ms"] = 0.0;
            return result;
        }

        auto src_it = title_to_id_.find(source);
        auto tgt_it = title_to_id_.find(target);

        if (src_it == title_to_id_.end() || tgt_it == title_to_id_.end()) {
            result["found"] = false;
            result["path"]  = py::list();
            result["distance"] = -1;
            result["computation_time_ms"] = 0.0;
            return result;
        }

        uint32_t src_id = src_it->second;
        uint32_t tgt_id = tgt_it->second;

        // BidirectionalBFS allocates local state — safe for concurrent calls
        // on the immutable CSR graph (no locking needed).
        BidirectionalBFS bfs(*forward_, *reverse_, hubs_.get());
        PathResult pr = bfs.find_path(src_id, tgt_id, id_to_title_);

        result["found"]    = pr.found;
        result["distance"] = pr.distance;
        result["computation_time_ms"] = pr.computation_time_ms;

        py::list path_list;
        for (const auto& title : pr.path_titles) {
            path_list.append(title);
        }
        result["path"] = path_list;

        return result;
    }

    /// Return engine statistics.
    py::dict stats() {
        py::dict s;
        if (loaded_.load(std::memory_order_acquire)) {
            s["num_nodes"] = forward_->num_nodes();
            s["num_edges"] = forward_->num_edges();
            s["num_hubs"]  = hubs_ ? hubs_->num_hubs() : 0u;
        } else {
            s["num_nodes"] = 0u;
            s["num_edges"] = 0u;
            s["num_hubs"]  = 0u;
        }
        return s;
    }

    /// Check whether a title exists in the loaded graph.
    bool title_exists(const std::string& title) {
        return title_to_id_.count(title) > 0;
    }

    /// Return outgoing neighbor titles for a given article (for graph viz).
    py::list get_neighbors(const std::string& title, int limit) {
        py::list result;
        if (!loaded_.load(std::memory_order_acquire)) return result;

        auto it = title_to_id_.find(title);
        if (it == title_to_id_.end()) return result;

        uint32_t node_id = it->second;
        const uint32_t* begin = forward_->neighbors_begin(node_id);
        const uint32_t* end = forward_->neighbors_end(node_id);

        int count = 0;
        for (const uint32_t* ptr = begin; ptr != end && count < limit; ++ptr, ++count) {
            if (*ptr < id_to_title_.size() && !id_to_title_[*ptr].empty()) {
                result.append(id_to_title_[*ptr]);
            }
        }
        return result;
    }

private:
    std::unique_ptr<CSRGraph>    forward_;
    std::unique_ptr<CSRGraph>    reverse_;
    std::unique_ptr<HubLabeling> hubs_;
    std::unique_ptr<ThreadPool>  pool_;

    std::unordered_map<std::string, uint32_t> title_to_id_;
    std::vector<std::string>                  id_to_title_;

    std::atomic<bool> loaded_;
};

} // namespace wikisolver

// ── pybind11 module definition ───────────────────────────────────
PYBIND11_MODULE(wiki_engine, m) {
    m.doc() = "High-performance C++ engine for Six Degrees of Wikipedia";

    py::class_<wikisolver::WikiGraphEngine>(m, "WikiGraphEngine")
        .def(py::init<>())
        .def("load", &wikisolver::WikiGraphEngine::load,
             py::arg("edge_file"), py::arg("title_file"),
             "Load graph from TSV edge and title files, then precompute hub labeling.")
        .def("find_path", &wikisolver::WikiGraphEngine::find_path,
             py::arg("source"), py::arg("target"),
             "Find shortest path between two Wikipedia articles by title.")
        .def("stats", &wikisolver::WikiGraphEngine::stats,
             "Return engine statistics (num_nodes, num_edges, num_hubs).")
        .def("title_exists", &wikisolver::WikiGraphEngine::title_exists,
             py::arg("title"),
             "Check if a title exists in the graph.")
        .def("get_neighbors", &wikisolver::WikiGraphEngine::get_neighbors,
             py::arg("title"), py::arg("limit") = 20,
             "Return outgoing neighbor titles for a given article.");
}
