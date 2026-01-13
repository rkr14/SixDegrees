import asyncio
import time
import random
import sys
import json
import httpx
import numpy as np

async def sample_titles(title_file, num_titles=5000):
    titles = []
    try:
        with open(title_file, "r", encoding="utf-8") as f:
            for _ in range(100000): # read up to 100k lines
                line = f.readline()
                if not line:
                    break
                parts = line.strip().split("\t")
                if len(parts) == 2:
                    titles.append(parts[1])
    except Exception as e:
        print(f"Error reading titles.tsv: {e}")
        # fallback titles if file not found
        return ["Main_Page", "United_States", "Wikipedia", "Science", "Earth", "History", "Technology"]
    
    if len(titles) > num_titles:
        return random.sample(titles, num_titles)
    return titles

async def send_request(client, url, src, tgt):
    start = time.perf_counter()
    try:
        response = await client.post(
            f"{url}/api/v1/path",
            json={"source": src, "target": tgt},
            timeout=10.0
        )
        latency = (time.perf_counter() - start) * 1000.0 # ms
        if response.status_code == 200:
            return latency, True
        return latency, False
    except Exception:
        latency = (time.perf_counter() - start) * 1000.0
        return latency, False

async def run_concurrency_tier(url, pairs, concurrency, duration_sec=5):
    client_limits = httpx.Limits(max_keepalive_connections=concurrency, max_connections=concurrency)
    async with httpx.AsyncClient(limits=client_limits) as client:
        sem = asyncio.Semaphore(concurrency)
        latencies = []
        success_count = 0
        total_requests = 0
        
        start_time = time.perf_counter()
        
        async def worker(src, tgt):
            nonlocal success_count, total_requests
            async with sem:
                if time.perf_counter() - start_time > duration_sec:
                    return
                latency, ok = await send_request(client, url, src, tgt)
                latencies.append(latency)
                total_requests += 1
                if ok:
                    success_count += 1

        tasks = []
        for _ in range(concurrency * 10): # pre-create tasks
            src, tgt = random.choice(pairs)
            tasks.append(asyncio.create_task(worker(src, tgt)))

        # Keep spawning tasks if duration not exceeded
        while time.perf_counter() - start_time < duration_sec:
            active_tasks = [t for t in tasks if not t.done()]
            if len(active_tasks) < concurrency:
                src, tgt = random.choice(pairs)
                tasks.append(asyncio.create_task(worker(src, tgt)))
            await asyncio.sleep(0.01)

        await asyncio.gather(*tasks, return_exceptions=True)
        
        total_elapsed = time.perf_counter() - start_time
        
        if not latencies:
            return {
                "concurrency": concurrency,
                "rps": 0.0,
                "mean_latency_ms": 0.0,
                "p95_latency_ms": 0.0,
                "p99_latency_ms": 0.0,
                "error_rate_pct": 100.0
            }
        
        latencies = np.array(latencies)
        error_rate = ((total_requests - success_count) / total_requests) * 100.0 if total_requests > 0 else 100.0
        
        return {
            "concurrency": concurrency,
            "rps": success_count / total_elapsed,
            "mean_latency_ms": float(np.mean(latencies)),
            "p95_latency_ms": float(np.percentile(latencies, 95)),
            "p99_latency_ms": float(np.percentile(latencies, 99)),
            "error_rate_pct": error_rate
        }

async def main():
    api_url = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8000"
    title_file = sys.argv[2] if len(sys.argv) > 2 else "/data/titles.tsv"

    print(f"[API Bench] Sampling valid titles from {title_file}...")
    titles = await sample_titles(title_file)
    print(f"[API Bench] Sampled {len(titles)} titles.")

    # Generate random pairs
    pairs = []
    for _ in range(5000):
        src = random.choice(titles)
        tgt = random.choice(titles)
        if src != tgt:
            pairs.append((src, tgt))

    tiers = [1, 10, 50, 100, 500]
    results = []

    print("[API Bench] Starting concurrent load testing...")
    for tier in tiers:
        print(f"[API Bench] Testing concurrency tier: {tier} virtual users...")
        tier_res = await run_concurrency_tier(api_url, pairs, tier)
        results.append(tier_res)
        print(f"  RPS: {tier_res['rps']:.2f}")
        print(f"  Mean Latency: {tier_res['mean_latency_ms']:.2f} ms")
        print(f"  p95 Latency: {tier_res['p95_latency_ms']:.2f} ms")
        print(f"  p99 Latency: {tier_res['p99_latency_ms']:.2f} ms")
        # Boolean condition logging rule check: format boolean as yes/no
        has_errors = "yes" if tier_res['error_rate_pct'] > 0 else "no"
        print(f"  Has Errors: {has_errors} (Error Rate: {tier_res['error_rate_pct']:.2f}%)")
        
        # Give the server a small breather
        await asyncio.sleep(1.0)

    # Save to temp file
    with open("api_benchmark_results.json", "w") as f:
        json.dump(results, f, indent=2)

if __name__ == "__main__":
    asyncio.run(main())
