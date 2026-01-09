"""Application configuration via environment variables.

Uses pydantic-settings to load configuration from environment variables
prefixed with ``WIKISOLVER_``.  A module-level singleton ``settings`` is
exported for convenient access throughout the application.
"""

from __future__ import annotations

from pydantic_settings import BaseSettings, SettingsConfigDict


class Settings(BaseSettings):
    """Central configuration for the Wikipedia Solver API.

    Every field can be overridden by setting an environment variable with the
    ``WIKISOLVER_`` prefix.  For example, ``WIKISOLVER_REDIS_URL`` overrides
    :pyattr:`redis_url`.
    """

    redis_url: str = "redis://127.0.0.1:6379"
    """Connection string for the Redis instance used for path caching."""

    graph_edge_file: str = "/data/edges.tsv"
    """Path to the TSV file containing graph edges."""

    graph_title_file: str = "/data/titles.tsv"
    """Path to the TSV file containing article title mappings."""

    cache_ttl: int = 3600
    """Time-to-live (in seconds) for cached path results."""

    thread_pool_size: int = 8
    """Number of worker threads used to dispatch blocking C++ engine calls."""

    api_host: str = "0.0.0.0"
    """Host address the API server binds to."""

    api_port: int = 8000
    """Port the API server listens on."""

    model_config = SettingsConfigDict(env_prefix="WIKISOLVER_")


settings = Settings()
"""Module-level singleton – import this instead of creating new instances."""
