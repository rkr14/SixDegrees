"""Async Redis cache wrapper for path-query results.

The cache is **best-effort** — if Redis is unreachable or a command fails the
application continues to function normally (the C++ engine is queried
directly).  All errors are logged as warnings rather than propagated.
"""

from __future__ import annotations

import logging
from typing import Any

import orjson
import redis.asyncio as aioredis

logger = logging.getLogger(__name__)


class RedisCache:
    """Thin async wrapper around Redis for caching path-finding results.

    Parameters
    ----------
    redis_url:
        Redis connection string, e.g. ``redis://localhost:6379``.
    ttl:
        Default time-to-live in seconds for cached entries.
    """

    def __init__(self, redis_url: str, ttl: int) -> None:
        self._redis_url = redis_url
        self._ttl = ttl
        self._redis: aioredis.Redis | None = None

    # ------------------------------------------------------------------
    # Lifecycle
    # ------------------------------------------------------------------

    async def connect(self) -> None:
        """Open a connection (pool) to Redis.

        Logs a warning and continues if Redis is unreachable so the
        application can still serve requests without caching.
        """
        try:
            self._redis = aioredis.from_url(
                self._redis_url,
                decode_responses=False,  # we handle bytes via orjson
                protocol=2,             # fallback to RESP2 to avoid HELLO command on older Redis
            )
            # Verify connectivity with a PING
            await self._redis.ping()
            logger.info("Connected to Redis at %s", self._redis_url)
        except Exception:
            logger.warning(
                "Failed to connect to Redis at %s — caching disabled",
                self._redis_url,
                exc_info=True,
            )
            self._redis = None

    async def disconnect(self) -> None:
        """Gracefully close the Redis connection."""
        if self._redis is not None:
            try:
                await self._redis.aclose()
                logger.info("Redis connection closed")
            except Exception:
                logger.warning("Error closing Redis connection", exc_info=True)
            finally:
                self._redis = None

    # ------------------------------------------------------------------
    # Cache operations
    # ------------------------------------------------------------------

    async def get_path(self, source: str, target: str) -> dict[str, Any] | None:
        """Return a cached path result, or ``None`` on cache miss / error.

        Parameters
        ----------
        source:
            Source article title (display form).
        target:
            Target article title (display form).
        """
        if self._redis is None:
            return None
        key = self._make_key(source, target)
        try:
            raw: bytes | None = await self._redis.get(key)
            if raw is not None:
                return orjson.loads(raw)
        except Exception:
            logger.warning("Redis GET failed for key %s", key, exc_info=True)
        return None

    async def set_path(self, source: str, target: str, result: dict[str, Any]) -> None:
        """Cache a path result with the configured TTL.

        Parameters
        ----------
        source:
            Source article title (display form).
        target:
            Target article title (display form).
        result:
            The dict returned by ``WikiGraphEngine.find_path``.
        """
        if self._redis is None:
            return
        key = self._make_key(source, target)
        try:
            await self._redis.set(key, orjson.dumps(result), ex=self._ttl)
        except Exception:
            logger.warning("Redis SET failed for key %s", key, exc_info=True)

    # ------------------------------------------------------------------
    # Helpers
    # ------------------------------------------------------------------

    @staticmethod
    def _make_key(source: str, target: str) -> str:
        """Build a deterministic cache key.

        Normalisation: lowercase, spaces → underscores.
        """
        norm_src = source.lower().replace(" ", "_")
        norm_tgt = target.lower().replace(" ", "_")
        return f"wikisolver:path:{norm_src}:{norm_tgt}"
