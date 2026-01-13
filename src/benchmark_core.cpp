#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <string>
#include <vector>
#include <fstream>

#include "bidirectional_bfs.h"
#include "graph_loader.h"
#include "hub_labeling.h"

int main(int argc, char* argv[]) {
    std::string edge_file = "/data/edges.tsv";
    std::string title_file = "/data/titles.tsv";

    if (argc > 1) edge_file = argv[1];
    if (argc > 2) title_file = argv[2];

    std::cout << "[Core Bench] Loading graph..." << std::endl;
    wikisolver::GraphLoader::LoadResult lr;
    try {
        lr = wikisolver::GraphLoader::load_tsv(edge_file, title_file);
    } catch (const std::exception& e) {
        std::cerr << "Error loading graph: " << e.what() << std::endl;
        return 1;
    }

    const uint32_t V = lr.forward->num_nodes();
    std::cout << "[Core Bench] Precomputing Hub Labeling..." << std::endl;
    wikisolver::HubLabeling hubs;
    hubs.precompute(*lr.forward, *lr.reverse);

    std::cout << "[Core Bench] Preparing 10,000 random samples..." << std::endl;
    // Collect valid node IDs (nodes that have titles)
    std::vector<uint32_t> valid_nodes;
    valid_nodes.reserve(V);
    for (uint32_t i = 0; i < V; ++i) {
        if (i < lr.id_to_title.size() && !lr.id_to_title[i].empty()) {
            valid_nodes.push_back(i);
        }
    }

    if (valid_nodes.size() < 2) {
        std::cerr << "Not enough valid nodes to perform benchmark." << std::endl;
        return 1;
    }

    std::mt19937 rng(42); // Seeded for reproducibility
    std::uniform_int_distribution<size_t> dist(0, valid_nodes.size() - 1);

    struct SampleResult {
        uint32_t src;
        uint32_t tgt;
        bool found_with_hl;
        bool found_without_hl;
        double time_us_with_hl;
        double time_us_without_hl;
        int32_t dist_with_hl;
        int32_t dist_without_hl;
        bool respects_log_bound_with_hl;
        bool respects_log_bound_without_hl;
    };

    std::vector<SampleResult> results;
    results.reserve(10000);

    const int log_bound = (V > 1)
        ? static_cast<int>(std::floor(std::log2(static_cast<double>(V))))
        : 1;

    wikisolver::BidirectionalBFS bfs_hl(*lr.forward, *lr.reverse, &hubs);
    wikisolver::BidirectionalBFS bfs_no_hl(*lr.forward, *lr.reverse, nullptr);

    std::cout << "[Core Bench] Running 10,000 path queries..." << std::endl;

    for (int i = 0; i < 10000; ++i) {
        uint32_t src = valid_nodes[dist(rng)];
        uint32_t tgt = valid_nodes[dist(rng)];
        while (src == tgt) {
            tgt = valid_nodes[dist(rng)];
        }

        // Measure with Hub Labeling
        auto t0 = std::chrono::high_resolution_clock::now();
        auto res_hl = bfs_hl.find_path(src, tgt, lr.id_to_title);
        auto t1 = std::chrono::high_resolution_clock::now();
        double time_us_hl = std::chrono::duration<double, std::micro>(t1 - t0).count();

        // Measure without Hub Labeling
        auto t2 = std::chrono::high_resolution_clock::now();
        auto res_no_hl = bfs_no_hl.find_path(src, tgt, lr.id_to_title);
        auto t3 = std::chrono::high_resolution_clock::now();
        double time_us_no_hl = std::chrono::duration<double, std::micro>(t3 - t2).count();

        // Verify theoretical log2 bound
        // Path distance should not exceed max_depth bound of floor(log2(V)), capped at 20 in the core implementation
        bool respects_hl = true;
        if (res_hl.found && res_hl.distance > log_bound) {
            respects_hl = false;
        }
        bool respects_no_hl = true;
        if (res_no_hl.found && res_no_hl.distance > log_bound) {
            respects_no_hl = false;
        }

        results.push_back({
            src, tgt,
            res_hl.found, res_no_hl.found,
            time_us_hl, time_us_no_hl,
            res_hl.distance, res_no_hl.distance,
            respects_hl, respects_no_hl
        });

        if ((i + 1) % 2000 == 0) {
            std::cout << "[Core Bench] Completed " << (i + 1) << "/10000 samples." << std::endl;
        }
    }

    // Compute aggregate statistics
    double total_us_hl = 0, total_us_no_hl = 0;
    int respects_count_hl = 0, respects_count_no_hl = 0;

    for (const auto& r : results) {
        total_us_hl += r.time_us_with_hl;
        total_us_no_hl += r.time_us_without_hl;
        if (r.respects_log_bound_with_hl) respects_count_hl++;
        if (r.respects_log_bound_without_hl) respects_count_no_hl++;
    }

    double avg_us_hl = total_us_hl / 10000.0;
    double avg_us_no_hl = total_us_no_hl / 10000.0;

    std::cout << "\n=== Core Algorithmic Latency Benchmark Results ===" << std::endl;
    std::cout << "Avg latency with Hub Labeling (us): " << avg_us_hl << std::endl;
    std::cout << "Avg latency without Hub Labeling (us): " << avg_us_no_hl << std::endl;
    std::cout << "Speedup factor: " << (avg_us_no_hl / avg_us_hl) << "x" << std::endl;
    std::cout << "Theoretical log2 bound: " << log_bound << std::endl;
    std::cout << "Respects log2 bound (Hub Labeling): " 
              << (respects_count_hl == 10000 ? "yes" : "no") << std::endl;
    std::cout << "Respects log2 bound (No Hub Labeling): " 
              << (respects_count_no_hl == 10000 ? "yes" : "no") << std::endl;

    // Save core benchmark results to a temp json file to be parsed by the orchestrator
    std::ofstream fout("core_benchmark_results.json");
    fout << "{\n";
    fout << "  \"avg_latency_us_with_hl\": " << avg_us_hl << ",\n";
    fout << "  \"avg_latency_us_without_hl\": " << avg_us_no_hl << ",\n";
    fout << "  \"speedup\": " << (avg_us_no_hl / avg_us_hl) << ",\n";
    fout << "  \"log2_bound\": " << log_bound << ",\n";
    fout << "  \"respects_log2_bound_with_hl\": \"" << (respects_count_hl == 10000 ? "yes" : "no") << "\",\n";
    fout << "  \"respects_log2_bound_without_hl\": \"" << (respects_count_no_hl == 10000 ? "yes" : "no") << "\"\n";
    fout << "}\n";
    fout.close();

    return 0;
}
