lgtm_add_gtest(ch10_taming_the_host_tests
  SOURCES hot_path_test.cpp tuning_test.cpp noise_load_test.cpp jitter_trial_test.cpp
  LINK_LIBRARIES measurement_harness line_simulator ch10_support Threads::Threads)
target_include_directories(ch10_taming_the_host_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../include)
