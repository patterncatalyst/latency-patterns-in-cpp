#include "ch10/jitter_trial.hpp"

#include "ch10/hot_path.hpp"
#include "ch10/noise_load.hpp"

namespace ch10 {

std::string to_string(Lane lane) {
    switch (lane) {
        case Lane::Untuned:
            return "untuned";
        case Lane::Pin:
            return "pin";
        case Lane::Rt:
            return "rt";
        case Lane::Mlock:
            return "mlock";
        case Lane::AllTamed:
            return "all-tamed";
    }
    return "unknown";
}

std::vector<Lane> all_lanes() { return {Lane::Untuned, Lane::Pin, Lane::Rt, Lane::Mlock, Lane::AllTamed}; }

namespace {

tuning::TuningResult not_requested(const char* reason) {
    return tuning::TuningResult{.applied = false, .detail = reason};
}

bool wants_affinity(Lane lane) { return lane == Lane::Pin || lane == Lane::AllTamed; }
bool wants_realtime(Lane lane) { return lane == Lane::Rt || lane == Lane::AllTamed; }
bool wants_memory_lock(Lane lane) { return lane == Lane::Mlock || lane == Lane::AllTamed; }

LaneTuningStatus apply_lane_tuning(Lane lane, const JitterTrialConfig& config) {
    LaneTuningStatus status;
    status.affinity = wants_affinity(lane) ? tuning::apply_cpu_affinity(config.hot_path_cpus)
                                            : not_requested("not applied: lane does not request affinity pinning");
    status.realtime = wants_realtime(lane) ? tuning::apply_realtime_scheduling(config.realtime_priority)
                                            : not_requested("not applied: lane does not request SCHED_FIFO");
    status.memory_lock = wants_memory_lock(lane) ? tuning::apply_memory_locking(config.prefault_bytes)
                                                  : not_requested("not applied: lane does not request memory locking");
    return status;
}

}  // namespace

JitterTrialResult run_jitter_trial(Lane lane, const JitterTrialConfig& config) {
    JitterTrialResult result;
    result.lane = lane;

    // Every allocation this trial needs happens before tuning is applied,
    // on purpose: starting the noise load's worker threads needs a fresh
    // thread stack each, and mlockall(MCL_FUTURE) (see tuning.hpp) locks
    // every allocation made *after* it runs, including those stacks, into
    // whatever RLIMIT_MEMLOCK headroom is left. Applying it first could
    // make the noise load's own startup fail under a tight limit instead of
    // this lane degrading gracefully the way tuning.hpp intends; applying
    // it last also matches how real latency-sensitive code uses mlockall,
    // right before the steady-state loop it protects, not at the top of
    // setup.
    NoiseLoad::Config noise_config;
    noise_config.worker_count = config.noise_worker_count;
    noise_config.housekeeping_cpus = config.noise_cpus;
    NoiseLoad noise(noise_config);
    noise.start();

    HotPath hot_path(HotPath::default_config(), config.burst_size);

    result.tuning_status = apply_lane_tuning(lane, config);

    // No expected_interval: back-to-back iterations have no fixed schedule
    // to fall behind (see measure::LatencyRecorder's coordinated-omission
    // correction, which needs one), the same reasoning as ch00's baseline
    // run before Ch1 introduces it.
    for (std::size_t i = 0; i < config.iteration_count; ++i) {
        result.recorder.record(hot_path.run_iteration());
    }

    noise.stop();
    return result;
}

}  // namespace ch10
