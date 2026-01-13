import asyncio
import time
import random
import sys
import json
import httpx
import redis.asyncio as aioredis
import numpy as np

async def sample_titles(title_file, num_titles=1000):
    titles = []
    try:
        with open(title_file, "r", encoding="utf-8") as f:
            for _ in range(50000):
                line = f.readline()
                if not line:
                    break
                parts = line.strip().split("\t")
                if len(parts) == 2:
                    titles.append(parts[1])
    except Exception:
        return ["Main_Page", "United_States", "Wikipedia", "Science", "Earth", "History", "Technology"]
    if len(titles) > num_titles:
        return random.sample(titles, num_titles)
    return titles

async def main():
    api_url = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:8000"
    redis_url = sys.argv[2] if len(sys.argv) > 2 else "redis://127.0.0.1:6379"
    title_file = sys.argv[3] if len(sys.argv) > 3 else "/data/titles.tsv"

    print(f"[Cache Bench] Connecting to Redis at {redis_url}...")
    r = aioredis.from_url(redis_url, protocol=2)
    
    # Flush cache to ensure true cold start
    try:
        await r.flushdb()
        print("[Cache Bench] Redis DB flushed successfully (cold start guaranteed).")
    except Exception as e:
        print(f"[Cache Bench] Warning: Flush DB failed: {e}")

    titles = await sample_titles(title_file)
    pairs = []
    for _ in range(100):
        src = random.choice(titles)
        tgt = random.choice(titles)
        if src != tgt:
            pairs.append((src, tgt))

    cold_latencies = []
    warm_latencies = []

    async with httpx.AsyncClient() as client:
        print("[Cache Bench] Measuring 100 queries (cold vs warm cache)...")
        for src, tgt in pairs:
            # 1. Cold Traversal (Cache Miss)
            start_cold = time.perf_counter()
            resp_cold = await client.post(f"{api_url}/api/v1/path", json={"source": src, "target": tgt}, timeout=10.0)
            elapsed_cold = (time.perf_counter() - start_cold) * 1000.0
            
            if resp_cold.status_code == 200:
                cold_latencies.append(elapsed_cold)
                
                # Make sure the cache set task in background has had a microsecond to run on the server
                await asyncio.sleep(0.05)

                # 2. Warm Traversal (Cache Hit)
                start_warm = time.perf_counter()
                resp_warm = await client.post(f"{api_url}/api/v1/path", json={"source": src, "target": tgt}, timeout=10.0)
                elapsed_warm = (time.perf_counter() - start_warm) * 1000.0
                
                if resp_warm.status_code == 200:
                    warm_latencies.append(elapsed_warm)

    # Measure connection pool / connected clients overhead
    redis_info = {}
    try:
        info = await r.info("clients")
        redis_info = {
            "connected_clients": int(info.get("connected_clients", 0)),
            "blocked_clients": int(info.get("blocked_clients", 0))
        }
    except Exception as e:
        print(f"[Cache Bench] Warning: Failed to query Redis clients info: {e}")
        redis_info = {
            "connected_clients": 0,
            "blocked_clients": 0
        }

    await r.aclose()

    avg_cold = np.mean(cold_latencies) if cold_latencies else 0.0
    avg_warm = np.mean(warm_latencies) if warm_latencies else 0.0
    speedup = avg_cold / avg_warm if avg_warm > 0 else 0.0

    print("\n=== Cache Efficiency Benchmark Results ===")
    print(f"Avg Cold Traversal Latency (ms): {avg_cold:.2f}")
    print(f"Avg Cached Traversal Latency (ms): {avg_warm:.2f}")
    print(f"Cache Speedup Factor: {speedup:.2f}x")
    print(f"Active Connected Clients in Redis: {redis_info['connected_clients']}")

    results = {
        "avg_cold_latency_ms": float(avg_cold),
        "avg_cached_latency_ms": float(avg_warm),
        "cache_speedup": float(speedup),
        "connected_clients": redis_info["connected_clients"]
    }

    with open("cache_benchmark_results.json", "w") as f:
        json.dump(results, f, indent=2)

if __name__ == "__main__":
    asyncio.run(main())
