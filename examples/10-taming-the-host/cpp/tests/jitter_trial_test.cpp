#include "ch10/jitter_trial.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string>

#ifdef __linux__
#include <sched.h>
#include <sys/mman.h>
#endif

namespace ch10 {
namespace {

JitterTrialConfig small_config() {
    JitterTrialConfig config;
    config.iteration_count = 500;    // small and fast: this is a correctness check, not a measurement
    config.noise_worker_count = 1;
    return config;
}

// The mlock and rt lanes drive run_jitter_trial() into the real
// apply_memory_locking/apply_realtime_scheduling syscalls (see
// tuning_test.cpp for why both are process-global and must be undone
// between tests in this one GoogleTest binary, not just between TuningTest
// cases).
class JitterTrialTest : public ::testing::Test {
protected:
    void TearDown() override {
#ifdef __linux__
        ::munlockall();
        sched_param param{};
        param.sched_priority = 0;
        ::sched_setscheduler(0, SCHED_OTHER, &param);
#endif
    }
};

TEST_F(JitterTrialTest, ToStringCoversEveryLane) {
    EXPECT_EQ(to_string(Lane::Untuned), "untuned");
    EXPECT_EQ(to_string(Lane::Pin), "pin");
    EXPECT_EQ(to_string(Lane::Rt), "rt");
    EXPECT_EQ(to_string(Lane::Mlock), "mlock");
    EXPECT_EQ(to_string(Lane::AllTamed), "all-tamed");
}

TEST_F(JitterTrialTest, AllLanesListsEveryLaneExactlyOnceInReportOrder) {
    const std::vector<Lane> lanes = all_lanes();
    ASSERT_EQ(lanes.size(), 5U);
    EXPECT_EQ(lanes.front(), Lane::Untuned);
    EXPECT_EQ(lanes.back(), Lane::AllTamed);
}

TEST_F(JitterTrialTest, UntunedLaneReturnsAWellFormedDistributionAndRequestsNoTuning) {
    const JitterTrialConfig config = small_config();
    const JitterTrialResult result = run_jitter_trial(Lane::Untuned, config);

    EXPECT_EQ(result.lane, Lane::Untuned);
    EXPECT_EQ(result.recorder.sample_count(), config.iteration_count);
    EXPECT_GE(result.recorder.percentile(50), 0.0);
    EXPECT_GE(result.recorder.percentile(99.9), result.recorder.percentile(50));

    // The untuned lane calls for none of the three techniques: every status
    // reports "not applied" because the lane never asked, not because the
    // host denied anything.
    EXPECT_FALSE(result.tuning_status.affinity.applied);
    EXPECT_NE(result.tuning_status.affinity.detail.find("does not request"), std::string::npos);
    EXPECT_FALSE(result.tuning_status.realtime.applied);
    EXPECT_NE(result.tuning_status.realtime.detail.find("does not request"), std::string::npos);
    EXPECT_FALSE(result.tuning_status.memory_lock.applied);
    EXPECT_NE(result.tuning_status.memory_lock.detail.find("does not request"), std::string::npos);
}

TEST_F(JitterTrialTest, PinLaneActuallyAttemptsAffinityButLeavesRealtimeAndMlockUnrequested) {
    JitterTrialConfig config = small_config();
    config.hot_path_cpus = {0};
    const JitterTrialResult result = run_jitter_trial(Lane::Pin, config);

    EXPECT_EQ(result.recorder.sample_count(), config.iteration_count);
    // Pinning CPU 0 does not require privilege, so this lane's affinity
    // detail is never the "does not request" sentinel; whatever the
    // outcome, the lane asked.
    EXPECT_EQ(result.tuning_status.affinity.detail.find("does not request"), std::string::npos);
    EXPECT_NE(result.tuning_status.realtime.detail.find("does not request"), std::string::npos);
    EXPECT_NE(result.tuning_status.memory_lock.detail.find("does not request"), std::string::npos);
}

TEST_F(JitterTrialTest, AllTamedLaneRequestsAllThreeTechniques) {
    JitterTrialConfig config = small_config();
    config.hot_path_cpus = {0};
    const JitterTrialResult result = run_jitter_trial(Lane::AllTamed, config);

    EXPECT_EQ(result.recorder.sample_count(), config.iteration_count);
    EXPECT_EQ(result.tuning_status.affinity.detail.find("does not request"), std::string::npos);
    EXPECT_EQ(result.tuning_status.realtime.detail.find("does not request"), std::string::npos);
    EXPECT_EQ(result.tuning_status.memory_lock.detail.find("does not request"), std::string::npos);
}

}  // namespace
}  // namespace ch10
