import subprocess
import json
import os
import sys

def format_bool(val):
    if isinstance(val, bool):
        return "yes" if val else "no"
    if isinstance(val, str):
        if val.lower() == "true" or val.lower() == "yes":
            return "yes"
        if val.lower() == "false" or val.lower() == "no":
            return "no"
    return val

def clean_dict_booleans(d):
    if isinstance(d, dict):
        return {k: clean_dict_booleans(format_bool(v)) for k, v in d.items()}
    if isinstance(d, list):
        return [clean_dict_booleans(x) for x in d]
    return d

def main():
    print("=== Launching Automated Benchmarking Suite ===")

    edge_file = os.environ.get("WIKISOLVER_GRAPH_EDGE_FILE", "/data/edges.tsv")
    title_file = os.environ.get("WIKISOLVER_GRAPH_TITLE_FILE", "/data/titles.tsv")
    redis_url = os.environ.get("WIKISOLVER_REDIS_URL", "redis://redis:6379")
    api_url = "http://127.0.0.1:8000"

    # 1. Run C++ Core Latency Benchmark
    print("\n[Step 1/3] Running Core C++ Algorithmic Latency Benchmark...")
    # Executable is built in the same working directory (/app/wiki_benchmark)
    # Find core benchmark binary dynamically
    binary_path = "./wiki_benchmark"
    if os.path.exists("./wiki_benchmark.exe"):
        binary_path = "./wiki_benchmark.exe"
    elif os.path.exists("build/wiki_benchmark.exe"):
        binary_path = "build/wiki_benchmark.exe"
    elif os.path.exists("build/wiki_benchmark"):
        binary_path = "build/wiki_benchmark"

    core_cmd = [binary_path, edge_file, title_file]
    try:
        subprocess.run(core_cmd, check=True)
    except subprocess.CalledProcessError as e:
        print(f"Error running C++ benchmark: {e}")
        sys.exit(1)

    # 2. Run API Load/Throughput Benchmark
    print("\n[Step 2/3] Running Concurrent Request & API Throughput Benchmark...")
    api_cmd = [sys.executable, "scripts/benchmark_api.py", api_url, title_file]
    try:
        subprocess.run(api_cmd, check=True)
    except subprocess.CalledProcessError as e:
        print(f"Error running API load-testing script: {e}")
        sys.exit(1)

    # 3. Run Cache Efficiency Benchmark
    print("\n[Step 3/3] Running Cache Efficiency Benchmark...")
    cache_cmd = [sys.executable, "scripts/benchmark_cache.py", api_url, redis_url, title_file]
    try:
        subprocess.run(cache_cmd, check=True)
    except subprocess.CalledProcessError as e:
        print(f"Error running cache benchmark script: {e}")
        sys.exit(1)

    # 4. Consolidate and Parse Results
    print("\n[Processing] Consolidating all metrics into benchmarks_report.json...")
    
    core_results = {}
    if os.path.exists("core_benchmark_results.json"):
        with open("core_benchmark_results.json", "r") as f:
            core_results = json.load(f)
            
    api_results = []
    if os.path.exists("api_benchmark_results.json"):
        with open("api_benchmark_results.json", "r") as f:
            api_results = json.load(f)

    cache_results = {}
    if os.path.exists("cache_benchmark_results.json"):
        with open("cache_benchmark_results.json", "r") as f:
            cache_results = json.load(f)

    report = {
        "core_algorithmic_latency": core_results,
        "concurrent_throughput_profiles": api_results,
        "cache_efficiency": cache_results
    }

    # Normalize all booleans to lowercase yes/no
    report = clean_dict_booleans(report)

    output_path = "benchmarks_report.json"
    with open(output_path, "w") as f:
        json.dump(report, f, indent=2)

    print(f"\n[Success] Benchmark report generated and saved to {output_path}")
    print("==============================================")

if __name__ == "__main__":
    main()
