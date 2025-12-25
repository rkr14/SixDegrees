include(GoogleTest)

# ── test_csr_graph ───────────────────────────────────────────────────────────
add_executable(test_csr_graph test_csr_graph.cpp)
target_link_libraries(test_csr_graph PRIVATE
    wikisolver_core
    GTest::gtest_main
)
gtest_discover_tests(test_csr_graph)

# ── test_bidirectional_bfs ───────────────────────────────────────────────────
add_executable(test_bidirectional_bfs test_bidirectional_bfs.cpp)
target_link_libraries(test_bidirectional_bfs PRIVATE
    wikisolver_core
    GTest::gtest_main
)
gtest_discover_tests(test_bidirectional_bfs)

# ── test_hub_labeling ───────────────────────────────────────────────────────
add_executable(test_hub_labeling test_hub_labeling.cpp)
target_link_libraries(test_hub_labeling PRIVATE
    wikisolver_core
    GTest::gtest_main
)
gtest_discover_tests(test_hub_labeling)
