cmake_minimum_required(VERSION 3.20)
project(WikipediaSolver VERSION 1.0.0 LANGUAGES CXX)

# ── C++ Standard ─────────────────────────────────────────────────────────────
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ── Compiler Warnings ───────────────────────────────────────────────────────
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ── Threading ────────────────────────────────────────────────────────────────
find_package(Threads REQUIRED)

# ── Python ───────────────────────────────────────────────────────────────────
find_package(Python3 COMPONENTS Interpreter Development REQUIRED)

# ── FetchContent: pybind11 ───────────────────────────────────────────────────
include(FetchContent)

FetchContent_Declare(
    pybind11
    GIT_REPOSITORY https://github.com/pybind/pybind11.git
    GIT_TAG        v2.12.0
)
FetchContent_MakeAvailable(pybind11)

# ── FetchContent: Google Test (only when testing) ────────────────────────────
if(BUILD_TESTING)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.14.0
    )
    # Prevent GoogleTest from overriding our compiler/linker settings on Windows
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

# ── Core Static Library ─────────────────────────────────────────────────────
add_library(wikisolver_core STATIC
    src/csr_graph.cpp
    src/bidirectional_bfs.cpp
    src/hub_labeling.cpp
    src/thread_pool.cpp
    src/graph_loader.cpp
)

target_include_directories(wikisolver_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(wikisolver_core PUBLIC
    Threads::Threads
)

# ── pybind11 Module ──────────────────────────────────────────────────────────
pybind11_add_module(wiki_engine src/bindings.cpp)

target_link_libraries(wiki_engine PRIVATE
    wikisolver_core
)

# ── Testing ──────────────────────────────────────────────────────────────────
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

# ── Benchmark ────────────────────────────────────────────────────────────────
add_executable(wiki_benchmark src/benchmark_core.cpp)
target_link_libraries(wiki_benchmark PRIVATE wikisolver_core)

