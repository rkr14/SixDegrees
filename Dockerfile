# ═══════════════════════════════════════════════════════════════════════════════
# Stage 1 — Builder: compile the C++ engine and pybind11 module
# ═══════════════════════════════════════════════════════════════════════════════
FROM ubuntu:22.04 AS builder

RUN apt-get update && apt-get install -y \
    build-essential cmake git \
    python3-dev python3-pip \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /build

COPY CMakeLists.txt .
COPY include/ include/
COPY src/ src/
COPY tests/ tests/

RUN mkdir build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF && \
    cmake --build . --parallel $(nproc)

# ═══════════════════════════════════════════════════════════════════════════════
# Stage 2 — Runtime: lightweight Python image with the compiled module
# ═══════════════════════════════════════════════════════════════════════════════
FROM python:3.11-slim

WORKDIR /app

COPY api/ api/
COPY frontend/ frontend/
COPY scripts/ scripts/
COPY --from=builder /build/build/wiki_engine*.so ./
COPY --from=builder /build/build/wiki_benchmark ./

RUN pip install --no-cache-dir -r api/requirements.txt

ENV PYTHONPATH=/app
EXPOSE 8000

CMD ["uvicorn", "api.main:app", "--host", "0.0.0.0", "--port", "8000"]
