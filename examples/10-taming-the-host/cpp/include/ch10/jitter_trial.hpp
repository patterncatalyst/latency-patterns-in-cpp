#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ch10/tuning.hpp"
#include "measure/latency_recorder.hpp"

namespace ch10 {

// The five runtime-selectable lanes (see _plans/r06-plan.md): which taming
// techniques a lane asks tuning.hpp to apply before its measured loop.
// CPU isolation (isolcpus/nohz_full) is a guest boot parameter, never a
// runtime lane; all_tamed pins onto whatever CPU set the caller configured
// as isolated, it does not isolate it itself.
enum class Lane : std::uint8_t {
    Untuned,
    Pin,
    Rt,
    Mlock,
    AllTamed,
};

[[nodiscard]] std::string to_string(Lane lane);

// Every lane, in report order: untuned first (the baseline), all_tamed
// last (every technique combined). The "all" lane selection on the command
// line (see main.cpp) runs exactly this sequence.
[[nodiscard]] std::vector<Lane> all_lanes();

// What each wrapper actually did for this lane's run (see tuning.hpp): a
// lane that does not call for a technique reports it as "not applied:
// lane does not request it", the same shape as a technique that was
// requested but denied by the host. Both are honest, labelled outcomes.
struct LaneTuningStatus {
    tuning::TuningResult affinity;
    tuning::TuningResult realtime;
    tuning::TuningResult memory_lock;
};

struct JitterTrialConfig {
    std::size_t iteration_count = 20'000;

    // Single-parcel passes per measured sample (see HotPath). A burst is long
    // enough for host jitter to land in the measured window; a single pass is
    // not. 1000 passes is a ~100us burst at a sub-microsecond per-pass cost.
    std::size_t burst_size = 1'000;

    // Affinity target for the pin/all_tamed lanes; empty means "no CPUs
    // requested" (see tuning::apply_cpu_affinity).
    std::vector<int> hot_path_cpus;
    // SCHED_FIFO priority (1..99) for the rt/all_tamed lanes.
    int realtime_priority = 50;
    // Heap bytes to prefault for the mlock/all_tamed lanes.
    std::size_t prefault_bytes = 64ULL * 1024 * 1024;

    // The background noise load every lane runs against, pin or not (see
    // noise_load.hpp): a lane's own tuning never changes how the noise
    // behaves, only what the hot path does about it.
    std::size_t noise_worker_count = 2;
    std::vector<int> noise_cpus;
};

struct JitterTrialResult {
    Lane lane = Lane::Untuned;
    LaneTuningStatus tuning_status;
    measure::LatencyRecorder recorder;
};

// Runs one lane end to end: applies the tuning wrappers this lane calls
// for, starts the background noise load, runs config.iteration_count
// scan-to-divert iterations through HotPath in a tight measured loop,
// stops the noise load, and returns the recorded distribution alongside
// what each wrapper actually did. See CLAUDE.md, "Measurement discipline":
// the recorder's public surface never exposes a mean, so that discipline
// holds for every lane without this function having to enforce it itself.
[[nodiscard]] JitterTrialResult run_jitter_trial(Lane lane, const JitterTrialConfig& config);

}  // namespace ch10
