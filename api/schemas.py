"""Pydantic v2 request / response schemas for the Wikipedia Solver API."""

from __future__ import annotations

from pydantic import BaseModel, field_validator


# ---------------------------------------------------------------------------
# Request models
# ---------------------------------------------------------------------------

class PathRequest(BaseModel):
    """Request body for the path-finding endpoint.

    Field validators automatically normalise article titles by stripping
    leading/trailing whitespace and replacing underscores with spaces (the
    canonical MediaWiki display form).
    """

    source: str
    target: str

    @field_validator("source", "target", mode="before")
    @classmethod
    def normalise_title(cls, v: str) -> str:
        """Strip whitespace and convert underscores to spaces."""
        if not isinstance(v, str):
            raise ValueError("must be a string")
        return v.strip().replace("_", " ")


# ---------------------------------------------------------------------------
# Response models
# ---------------------------------------------------------------------------

class PathResponse(BaseModel):
    """Successful response from the path-finding endpoint."""

    found: bool
    path: list[str]
    distance: int
    computation_time_ms: float
    cached: bool
    source: str
    target: str


class HealthResponse(BaseModel):
    """Response from the health-check endpoint."""

    status: str
    graph_loaded: bool
    nodes: int | None = None
    edges: int | None = None


class StatsResponse(BaseModel):
    """Response from the graph statistics endpoint."""

    num_nodes: int
    num_edges: int
    num_hubs: int


class ErrorResponse(BaseModel):
    """Generic error envelope returned on 4xx / 5xx responses."""

    detail: str


class NeighborsResponse(BaseModel):
    """Response from the neighbors endpoint."""

    title: str
    neighbors: list[str]
