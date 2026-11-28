#include "ch10/tuning.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string>

#ifdef __linux__
#include <sched.h>
#include <sys/mman.h>
#endif

namespace ch10::tuning {
namespace {

// This suite runs as the ordinary unprivileged user every script in this
// repo runs as (see CLAUDE.md, "Never change the development host"): it
// exists to prove the graceful-degradation contract, not to prove the
// techniques work, which only the in-guest run under
// lgtm-systems-programming can show. A test environment that happens to
// run as root (CAP_SYS_NICE/CAP_IPC_LOCK already held) would take the
// applied path instead; that case is skipped rather than failed, since
// this suite's job is the denied path, not a claim about the host it
// happens to run on.
//
// GoogleTest runs every test in this binary inside one process, and
// mlockall(MCL_FUTURE) is process-global and sticky until munlockall(): if
// a memory-locking test's call to apply_memory_locking() actually succeeds
// on a permissive host, every later test in this same process (including
// NoiseLoadTest and JitterTrialTest's own std::jthread creation elsewhere
// in this suite) would otherwise start failing thread/stack allocations
// against the locked-memory limit. TearDown() below undoes that
// unconditionally, Linux-only to match tuning.cpp, so this suite's own
// side effects never leak into tests that run after it. The same applies
// to SCHED_FIFO: it is thread-directed (sched_setscheduler(0, ...) targets
// the calling thread), but a new std::jthread by default inherits its
// creator's scheduling policy, so a test that left this thread at
// SCHED_FIFO could silently promote every worker thread a later test
// spawns from it.
class TuningTest : public ::testing::Test {
protected:
    void TearDown() override {
#ifdef __linux__
        ::munlockall();  // harmless no-op if nothing was ever locked
        sched_param param{};
        param.sched_priority = 0;
        ::sched_setscheduler(0, SCHED_OTHER, &param);  // harmless no-op if already SCHED_OTHER
#endif
    }
};

TEST_F(TuningTest, CpuAffinityWithNoCpusRequestedIsNotAppliedByDesign) {
    const TuningResult result = apply_cpu_affinity({});
    EXPECT_FALSE(result.applied);
    EXPECT_NE(result.detail.find("no CPUs requested"), std::string::npos);
}

TEST_F(TuningTest, CpuAffinityWithCurrentCpuReportsAWellFormedResult) {
    // Pinning to CPU 0 does not require elevated privilege on a normal
    // Linux host; this checks the call is well-behaved (no crash, a
    // non-empty detail either way), not that it is denied.
    const std::array<int, 1> cpus{0};
    const TuningResult result = apply_cpu_affinity(cpus);
    EXPECT_FALSE(result.detail.empty());
}

TEST_F(TuningTest, RealtimeSchedulingDegradesGracefullyWhenDenied) {
    const TuningResult result = apply_realtime_scheduling(50);
    if (result.applied) {
        GTEST_SKIP() << "process already holds CAP_SYS_NICE (or runs as root); "
                        "cannot exercise the denied path on this host";
    }
    EXPECT_FALSE(result.applied);
    EXPECT_FALSE(result.detail.empty());
    EXPECT_NE(result.detail.find("sched_setscheduler"), std::string::npos);
}

TEST_F(TuningTest, MemoryLockingDegradesGracefullyWhenDeniedButStillPrefaults) {
    constexpr std::size_t prefault_bytes = 4096;
    const TuningResult result = apply_memory_locking(prefault_bytes);
    if (result.applied) {
        GTEST_SKIP() << "process already holds CAP_IPC_LOCK (or runs as root); "
                        "cannot exercise the denied path on this host";
    }
    EXPECT_FALSE(result.applied);
    EXPECT_FALSE(result.detail.empty());
    EXPECT_NE(result.detail.find("mlockall"), std::string::npos);
    // The prefault touch is never privileged (see tuning.hpp): it runs and
    // is noted in the detail even though the lock itself was denied.
    EXPECT_NE(result.detail.find("prefault"), std::string::npos);
}

TEST_F(TuningTest, MemoryLockingWithNoPrefaultBytesStillReportsLockStatus) {
    const TuningResult result = apply_memory_locking(0);
    // Whatever the lock outcome, zero prefault bytes means no prefault note
    // is appended.
    EXPECT_EQ(result.detail.find("prefault"), std::string::npos);
}

// A prefault request large enough to make mlockall's own MCL_FUTURE
// enforcement reject this very allocation is exercised end to end by
// JitterTrialTest.AllTamedLaneRequestsAllThreeTechniques (which runs
// JitterTrialConfig's real 64 MiB default prefault through this same
// wrapper): the fix lives in apply_memory_locking's try/catch around the
// prefault allocation (see tuning.cpp), not in a dedicated unit test here,
// since deliberately sizing a prefault request against this host's actual
// RLIMIT_MEMLOCK would be either a no-op (too small) or a real risk of
// exhausting host memory before the kernel's MCL_FUTURE check can reject
// it (too large, if mlockall itself happens to fail first on this run).

}  // namespace
}  // namespace ch10::tuning
