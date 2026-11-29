lgtm_add_gtest(ch12_inter_vm_ipc_tests
  SOURCES shm_ring_test.cpp
  LINK_LIBRARIES measurement_harness ch12_support Threads::Threads)
target_include_directories(ch12_inter_vm_ipc_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../include)
