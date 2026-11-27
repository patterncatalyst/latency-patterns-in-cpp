#include "ch10/hot_path.hpp"

#include <gtest/gtest.h>

namespace ch10 {
namespace {

TEST(HotPathTest, RunIterationReturnsANonNegativeDuration) {
    HotPath hot_path;
    const std::chrono::duration<double> span = hot_path.run_iteration();
    EXPECT_GE(span.count(), 0.0);
}

TEST(HotPathTest, RepeatedIterationsAllSucceed) {
    HotPath hot_path;
    for (int i = 0; i < 200; ++i) {
        EXPECT_GE(hot_path.run_iteration().count(), 0.0);
    }
}

}  // namespace
}  // namespace ch10
