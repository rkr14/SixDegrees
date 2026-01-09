"""FastAPI application for the Six Degrees of Wikipedia solver.

Lifecycle
---------
* **Startup** — loads the C++ graph engine, opens a Redis connection, and
  creates a :class:`~concurrent.futures.ThreadPoolExecutor` for offloading
  blocking BFS calls.
* **Shutdown** — tears down Redis and the thread pool.

The C++ ``WikiGraphEngine.find_path`` is thread-safe (immutable CSR graph,
thread-local BFS state), so dispatching via ``run_in_executor`` is safe and
keeps the async event loop responsive.
"""

from __future__ import annotations

import asyncio
import logging
import time
from collections.abc import AsyncIterator
from concurrent.futures import ThreadPoolExecutor
from contextlib import asynccontextmanager
from typing import Any

from fastapi import FastAPI, HTTPException, Request
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import ORJSONResponse
from fastapi.staticfiles import StaticFiles
import os

from api.cache import RedisCache
from api.config import settings
from api.schemas import (
    ErrorResponse,
    HealthResponse,
    NeighborsResponse,
    PathRequest,
    PathResponse,
    StatsResponse,
)

logger = logging.getLogger(__name__)


# ======================================================================
# Lifespan
# ======================================================================

@asynccontextmanager
async def lifespan(app: FastAPI) -> AsyncIterator[None]:
    """Manage application startup and shutdown resources."""

    # --- startup ---------------------------------------------------------
    logger.info("Loading C++ graph engine …")

    # On Windows with MinGW builds, add the MinGW bin dir so runtime DLLs are found
    mingw_bin = os.path.join(os.environ.get("MSYSTEM_PREFIX", r"C:\msys64\mingw64"), "bin")
    if os.path.isdir(mingw_bin) and hasattr(os, "add_dll_directory"):
        os.add_dll_directory(mingw_bin)

    import wiki_engine  # pybind11 module

    engine = wiki_engine.WikiGraphEngine()
    engine.load(settings.graph_edge_file, settings.graph_title_file)
    logger.info("Graph loaded successfully")

    executor = ThreadPoolExecutor(
        max_workers=settings.thread_pool_size,
        thread_name_prefix="bfs-worker",
    )

    cache = RedisCache(redis_url=settings.redis_url, ttl=settings.cache_ttl)
    await cache.connect()

    # Stash in app.state so route handlers can access them
    app.state.engine = engine
    app.state.executor = executor
    app.state.cache = cache

    yield  # ← application is running

    # --- shutdown --------------------------------------------------------
    await cache.disconnect()
    executor.shutdown(wait=False)
    logger.info("Shutdown complete")


# ======================================================================
# Application factory
# ======================================================================

app = FastAPI(
    title="Six Degrees of Wikipedia",
    description="Find the shortest link-path between any two Wikipedia articles.",
    version="1.0.0",
    lifespan=lifespan,
    default_response_class=ORJSONResponse,
)

# ----- CORS (permissive for development) --------------------------------
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


# ----- Request-timing middleware -----------------------------------------

@app.middleware("http")
async def add_process_time_header(request: Request, call_next):
    """Attach an ``X-Process-Time`` header (seconds) to every response."""
    start = time.perf_counter()
    response = await call_next(request)
    response.headers["X-Process-Time"] = f"{time.perf_counter() - start:.4f}"
    return response


# ======================================================================
# Exception handlers
# ======================================================================

@app.exception_handler(404)
async def not_found_handler(_request: Request, exc: HTTPException) -> ORJSONResponse:
    """Return a structured error body for 404 responses."""
    detail = getattr(exc, "detail", "Not found")
    return ORJSONResponse(
        status_code=404,
        content=ErrorResponse(detail=detail).model_dump(),
    )


@app.exception_handler(500)
async def internal_error_handler(_request: Request, _exc: Exception) -> ORJSONResponse:
    """Return a structured error body for unhandled server errors."""
    return ORJSONResponse(
        status_code=500,
        content=ErrorResponse(detail="Internal server error").model_dump(),
    )


# ======================================================================
# Routes
# ======================================================================

@app.post(
    "/api/v1/path",
    response_model=PathResponse,
    responses={404: {"model": ErrorResponse}, 500: {"model": ErrorResponse}},
    summary="Find shortest path between two Wikipedia articles",
)
async def find_path(body: PathRequest, request: Request) -> PathResponse:
    """Find the shortest link-path from *source* to *target*.

    Steps
    -----
    1. Validate that both titles exist in the graph.
    2. Check the Redis cache for a previous result.
    3. On cache miss, dispatch to the C++ engine via the thread pool.
    4. Asynchronously cache the result (fire-and-forget).
    """
    engine = request.app.state.engine
    executor: ThreadPoolExecutor = request.app.state.executor
    cache: RedisCache = request.app.state.cache

    # Normalize: Wikipedia dumps use underscores, UI uses spaces
    source = body.source.replace(" ", "_")
    target = body.target.replace(" ", "_")

    # 1. Title existence check
    if not engine.title_exists(source):
        raise HTTPException(status_code=404, detail=f"Article not found: {source!r}")
    if not engine.title_exists(target):
        raise HTTPException(status_code=404, detail=f"Article not found: {target!r}")

    # 2. Cache lookup
    cached_result = await cache.get_path(source, target)
    if cached_result is not None:
        cached_path = [t.replace("_", " ") for t in cached_result["path"]] if cached_result.get("path") else []
        return PathResponse(
            found=cached_result["found"],
            path=cached_path,
            distance=cached_result["distance"],
            computation_time_ms=cached_result["computation_time_ms"],
            cached=True,
            source=source.replace("_", " "),
            target=target.replace("_", " "),
        )

    # 3. Dispatch blocking BFS to thread pool
    loop = asyncio.get_running_loop()
    result: dict[str, Any] = await loop.run_in_executor(
        executor,
        engine.find_path,
        source,
        target,
    )

    # 4. Fire-and-forget cache write
    if result.get("found"):
        asyncio.create_task(cache.set_path(source, target, result))

    # 5. Build response — convert underscores back to spaces for display
    display_path = [t.replace("_", " ") for t in result["path"]] if result.get("path") else []
    return PathResponse(
        found=result["found"],
        path=display_path,
        distance=result["distance"],
        computation_time_ms=result["computation_time_ms"],
        cached=False,
        source=source.replace("_", " "),
        target=target.replace("_", " "),
    )


@app.get(
    "/api/v1/health",
    response_model=HealthResponse,
    summary="Health check",
)
async def health(request: Request) -> HealthResponse:
    """Return the current health status of the service."""
    engine = getattr(request.app.state, "engine", None)
    if engine is None:
        return HealthResponse(status="unavailable", graph_loaded=False)

    try:
        stats = engine.stats()
        return HealthResponse(
            status="ok",
            graph_loaded=True,
            nodes=stats["num_nodes"],
            edges=stats["num_edges"],
        )
    except Exception:
        logger.exception("Failed to retrieve engine stats")
        return HealthResponse(status="degraded", graph_loaded=False)


@app.get(
    "/api/v1/stats",
    response_model=StatsResponse,
    summary="Graph statistics",
)
async def stats(request: Request) -> StatsResponse:
    """Return summary statistics about the loaded Wikipedia link graph."""
    engine = request.app.state.engine
    raw = engine.stats()
    return StatsResponse(
        num_nodes=raw["num_nodes"],
        num_edges=raw["num_edges"],
        num_hubs=raw["num_hubs"],
    )


@app.get(
    "/api/v1/neighbors/{title:path}",
    response_model=NeighborsResponse,
    responses={404: {"model": ErrorResponse}},
    summary="Get outgoing neighbors of an article",
)
async def neighbors(title: str, request: Request, limit: int = 20) -> NeighborsResponse:
    """Return outgoing link titles for a given article."""
    engine = request.app.state.engine
    # Normalize spaces to underscores for graph lookup
    normalized = title.replace(" ", "_")
    if not engine.title_exists(normalized):
        raise HTTPException(status_code=404, detail=f"Article not found: {title!r}")
    neighbor_list = engine.get_neighbors(normalized, limit)
    # Convert back to spaces for display
    display_neighbors = [t.replace("_", " ") for t in neighbor_list]
    return NeighborsResponse(title=title.replace("_", " "), neighbors=display_neighbors)


# ----- Static frontend files ------------------------------------------------
_frontend_dir = os.path.join(os.path.dirname(os.path.dirname(__file__)), "frontend")
if os.path.isdir(_frontend_dir):
    app.mount("/", StaticFiles(directory=_frontend_dir, html=True), name="frontend")


# ======================================================================
# Entrypoint (for direct execution / debugging)
# ======================================================================

if __name__ == "__main__":
    import uvicorn

    uvicorn.run(
        "api.main:app",
        host=settings.api_host,
        port=settings.api_port,
        reload=False,
        log_level="info",
    )
