lgtm_add_gtest(ch13_rdma_remote_memory_tests
  SOURCES rdma_pattern_test.cpp)
target_include_directories(ch13_rdma_remote_memory_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../include)
