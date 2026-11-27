#include "ch10/noise_load.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace ch10 {
namespace {

// This is the multithreaded part of this chapter: NoiseLoad owns
// std::jthread workers, and the lifecycle here (start, run briefly, stop,
// and the destructor path) is exactly what must be clean under
// ThreadSanitizer (see noise_load.hpp's class comment on member ordering).
// Run this suite looped under the tsan preset before trusting it.

TEST(NoiseLoadTest, NotRunningBeforeStart) {
    NoiseLoad::Config config;
    config.worker_count = 1;
    NoiseLoad load(config);
    EXPECT_FALSE(load.running());
    EXPECT_EQ(load.total_iterations(), 0U);
}

TEST(NoiseLoadTest, StartsRunsAndStopsCleanly) {
    NoiseLoad::Config config;
    config.worker_count = 2;
    config.churn_block_bytes = 4096;
    NoiseLoad load(config);

    load.start();
    EXPECT_TRUE(load.running());
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    load.stop();

    EXPECT_FALSE(load.running());
    EXPECT_GT(load.total_iterations(), 0U);
}

TEST(NoiseLoadTest, StartIsIdempotent) {
    NoiseLoad::Config config;
    config.worker_count = 2;
    NoiseLoad load(config);

    load.start();
    load.start();  // must not spawn a second set of workers or crash
    EXPECT_TRUE(load.running());
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    load.stop();
    load.stop();  // must not double-join or crash
    EXPECT_FALSE(load.running());
}

TEST(NoiseLoadTest, StopBeforeStartIsANoOp) {
    NoiseLoad::Config config;
    NoiseLoad load(config);
    load.stop();  // never started; must not crash
    EXPECT_FALSE(load.running());
}

TEST(NoiseLoadTest, DestructorJoinsRunningWorkersWithoutStop) {
    NoiseLoad::Config config;
    config.worker_count = 2;
    {
        NoiseLoad load(config);
        load.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        // No explicit stop(): the destructor must request_stop() + join
        // every worker before this scope's other locals (none here, but see
        // noise_load.hpp's member-ordering rule) are destroyed.
    }
    SUCCEED();
}

TEST(NoiseLoadTest, HousekeepingCpuPinningNeverPreventsTheLoadFromRunning) {
    // Best-effort pinning (see worker_loop): even if the pin itself is
    // denied or the CPU id is out of range on this host, the churn loop
    // must still run.
    NoiseLoad::Config config;
    config.worker_count = 1;
    config.housekeeping_cpus = {0};
    NoiseLoad load(config);

    load.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    load.stop();

    EXPECT_GT(load.total_iterations(), 0U);
}

}  // namespace
}  // namespace ch10
