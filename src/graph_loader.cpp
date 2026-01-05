#include "graph_loader.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace wikisolver {

GraphLoader::LoadResult
GraphLoader::load_tsv(const std::string& edge_file, const std::string& title_file) {
    LoadResult lr;

    // ── 1. Load title mapping ────────────────────────────────────
    {
        std::ifstream fin(title_file);
        if (!fin.is_open()) {
            throw std::runtime_error("Cannot open title file: " + title_file);
        }

        uint32_t max_id = 0;
        std::string line;
        std::vector<std::pair<uint32_t, std::string>> raw_titles;
        raw_titles.reserve(1'000'000);

        while (std::getline(fin, line)) {
            if (line.empty()) continue;
            auto tab_pos = line.find('\t');
            if (tab_pos == std::string::npos) continue;

            uint32_t page_id = static_cast<uint32_t>(std::stoul(line.substr(0, tab_pos)));
            std::string title = line.substr(tab_pos + 1);
            if (page_id > max_id) max_id = page_id;
            raw_titles.emplace_back(page_id, std::move(title));
        }

        lr.id_to_title.resize(static_cast<size_t>(max_id) + 1);
        for (auto& [id, t] : raw_titles) {
            lr.id_to_title[id] = t;
            lr.title_to_id[t]  = id;
        }

        std::cout << "[GraphLoader] Loaded " << raw_titles.size()
                  << " titles (max id = " << max_id << ")." << std::endl;
    }

    const uint32_t num_nodes = static_cast<uint32_t>(lr.id_to_title.size());

    // ── 2. First pass: count edges per source ────────────────────
    uint64_t total_edges = 0;
    auto degree = std::make_unique<uint32_t[]>(static_cast<size_t>(num_nodes));
    std::memset(degree.get(), 0, static_cast<size_t>(num_nodes) * sizeof(uint32_t));

    {
        std::ifstream fin(edge_file);
        if (!fin.is_open()) {
            throw std::runtime_error("Cannot open edge file: " + edge_file);
        }

        std::string line;
        while (std::getline(fin, line)) {
            if (line.empty()) continue;
            auto tab_pos = line.find('\t');
            if (tab_pos == std::string::npos) continue;

            uint32_t src = static_cast<uint32_t>(std::stoul(line.substr(0, tab_pos)));
            if (src < num_nodes) {
                ++degree[src];
                ++total_edges;
            }
        }
    }

    std::cout << "[GraphLoader] First pass done: " << total_edges << " edges." << std::endl;

    // ── 3. Build row_ptr via prefix sum ──────────────────────────
    auto row_ptr = std::make_unique<uint32_t[]>(static_cast<size_t>(num_nodes) + 1);
    row_ptr[0] = 0;
    for (uint32_t i = 0; i < num_nodes; ++i) {
        row_ptr[i + 1] = row_ptr[i] + degree[i];
    }

    // ── 4. Second pass: fill col_idx ─────────────────────────────
    auto col_idx = std::make_unique<uint32_t[]>(static_cast<size_t>(total_edges));
    // Reuse degree array as position tracker.
    auto pos = std::make_unique<uint32_t[]>(static_cast<size_t>(num_nodes));
    std::memcpy(pos.get(), row_ptr.get(), static_cast<size_t>(num_nodes) * sizeof(uint32_t));

    {
        std::ifstream fin(edge_file);
        if (!fin.is_open()) {
            throw std::runtime_error("Cannot open edge file on second pass: " + edge_file);
        }

        std::string line;
        while (std::getline(fin, line)) {
            if (line.empty()) continue;
            auto tab_pos = line.find('\t');
            if (tab_pos == std::string::npos) continue;

            uint32_t src = static_cast<uint32_t>(std::stoul(line.substr(0, tab_pos)));
            uint32_t dst = static_cast<uint32_t>(std::stoul(line.substr(tab_pos + 1)));

            if (src < num_nodes && dst < num_nodes) {
                col_idx[pos[src]++] = dst;
            }
        }
    }

    std::cout << "[GraphLoader] Second pass done. Building CSR..." << std::endl;

    lr.forward = std::make_unique<CSRGraph>(
        num_nodes, total_edges, std::move(row_ptr), std::move(col_idx));

    // ── 5. Build reverse CSR ─────────────────────────────────────
    std::cout << "[GraphLoader] Building reverse CSR..." << std::endl;
    auto rev = build_reverse_csr(*lr.forward);
    lr.reverse = std::make_unique<CSRGraph>(std::move(rev));

    std::cout << "[GraphLoader] Load complete: " << num_nodes << " nodes, "
              << total_edges << " edges." << std::endl;

    return lr;
}

} // namespace wikisolver
