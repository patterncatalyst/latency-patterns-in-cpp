// examples/10-taming-the-host/cpp/src/main.cpp
//
// Chapter 10: the scan-to-divert hot path, run in a tight measured loop
// against a reproducible background noise load, with CPU affinity,
// SCHED_FIFO real-time scheduling, and mlockall memory locking applied as
// runtime-selectable lanes (see CLAUDE.md, "The spine";
// _plans/r06-plan.md). CPU isolation (isolcpus/nohz_full) is a guest boot
// parameter, not a lane here: this binary never touches the host it runs
// on (see CLAUDE.md, "Never change the development host"), so every
// tuning wrapper (see ch10/tuning.hpp) degrades to a labelled "not
// applied" when run unprivileged, and this is the expected result on the
// unprivileged development host. Only the in-guest run inside a throwaway
// `lowlat-*` KVM VM actually applies them.
//
// Usage: ch10_taming_the_host <lane> <results-dir> <scrub-script> [python3]
//   <lane> is one of: untuned, pin, rt, mlock, all-tamed, all
//   (all runs every lane above, in that order, in one process).
//   The trailing three arguments follow every prior chapter's contract.
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "ch10/jitter_trial.hpp"
#include "measure/latency_recorder.hpp"
#include "measure/logging.hpp"
#include "measure/scrub.hpp"

namespace {

namespace fs = std::filesystem;
using measure::Histogram;
using measure::LatencyRecorder;

std::string read_profile_header(std::istream& in) {
    std::ostringstream header;
    std::string line;
    while (std::getline(in, line)) {
        header << line << '\n';
    }
    return header.str();
}

std::string render_histogram(const Histogram& hist) {
    std::ostringstream out;
    const auto max_count = *std::ranges::max_element(hist.counts);
    constexpr int bar_width = 40;
    for (std::size_t i = 0; i < hist.counts.size(); ++i) {
        const double bucket_start_us = (hist.min_value + (static_cast<double>(i) * hist.bucket_width)) * 1e6;
        const double bucket_end_us = bucket_start_us + (hist.bucket_width * 1e6);
        const auto filled = max_count == 0 ? 0 : static_cast<int>(hist.counts[i] * bar_width / max_count);
        out << std::fixed << std::setprecision(3) << std::setw(10) << bucket_start_us << " us - " << std::setw(10)
            << bucket_end_us << " us | " << std::string(static_cast<std::size_t>(filled), '#') << ' '
            << hist.counts[i] << '\n';
    }
    return out.str();
}

// Lane names use a hyphen on the command line ("all-tamed") but an
// underscore as a results-file key prefix, matching every other chapter's
// KEY=value identifiers (e.g. ch09's "offpath_p50_us").
std::string key_prefix(ch10::Lane lane) {
    std::string prefix = ch10::to_string(lane);
    std::ranges::replace(prefix, '-', '_');
    return prefix;
}

std::optional<ch10::Lane> parse_lane(std::string_view arg) {
    for (const ch10::Lane lane : ch10::all_lanes()) {
        if (ch10::to_string(lane) == arg) {
            return lane;
        }
    }
    return std::nullopt;
}

void write_tuning_field(std::ostream& out, const std::string& prefix, const char* field,
                         const ch10::tuning::TuningResult& result) {
    out << prefix << "_" << field << "_applied=" << (result.applied ? 1 : 0) << '\n';
    out << prefix << "_" << field << "_detail=" << result.detail << '\n';
}

void write_lane(std::ostream& out, const ch10::JitterTrialResult& trial) {
    const std::string prefix = key_prefix(trial.lane);
    const LatencyRecorder& recorder = trial.recorder;

    out << "\n# --- lane: " << ch10::to_string(trial.lane) << " ---\n";
    write_tuning_field(out, prefix, "affinity", trial.tuning_status.affinity);
    write_tuning_field(out, prefix, "realtime", trial.tuning_status.realtime);
    write_tuning_field(out, prefix, "memory_lock", trial.tuning_status.memory_lock);

    out << prefix << "_sample_count=" << recorder.sample_count() << '\n';
    if (recorder.sample_count() == 0) {
        return;
    }
    out << prefix << "_p50_us=" << std::fixed << std::setprecision(3) << recorder.percentile(50) * 1e6 << '\n';
    out << prefix << "_p99_us=" << recorder.percentile(99) * 1e6 << '\n';
    out << prefix << "_p999_us=" << recorder.percentile(99.9) * 1e6 << '\n';
    out << "# " << prefix << " scan-to-divert histogram (microseconds, count, bar)\n";
    out << render_histogram(recorder.histogram());
}

// Picks a hot-path CPU and a disjoint set of housekeeping CPUs for the
// noise load from whatever this host reports (see
// std::thread::hardware_concurrency()). This is best-effort topology, not
// a claim about isolation: on the unprivileged development host nothing
// stops the scheduler from moving either set around, which is exactly why
// every tuning wrapper reports its own applied/not-applied status rather
// than trusting this placement (see ch10/tuning.hpp). The in-guest run
// pins onto the guest's actual isolated CPU instead (see
// _plans/r06-plan.md).
struct CpuPlan {
    std::vector<int> hot_path_cpus;
    std::vector<int> noise_cpus;
};

CpuPlan plan_cpus() {
    const unsigned hardware_count = std::max(1U, std::thread::hardware_concurrency());
    CpuPlan plan;
    const int hot_path_cpu = static_cast<int>(hardware_count - 1);
    plan.hot_path_cpus = {hot_path_cpu};
    for (unsigned cpu = 0; cpu < hardware_count - 1; ++cpu) {
        plan.noise_cpus.push_back(static_cast<int>(cpu));
    }
    if (plan.noise_cpus.empty()) {
        plan.noise_cpus = {hot_path_cpu};  // single-CPU host: noise shares the only CPU there is
    }
    return plan;
}

int run_chapter10(int argc, char** argv);

}  // namespace

int main(int argc, char** argv) {
    // Every lane can throw (sched_setscheduler/mlockall failures surface as
    // errno-carrying TuningResult values, never exceptions, but filesystem
    // and std::bad_alloc paths still can): main() itself must not let one
    // escape uncaught, so the real work lives in run_chapter10().
    try {
        return run_chapter10(argc, argv);
    } catch (const std::exception& error) {
        spdlog::error("ch10_taming_the_host: {}", error.what());
        return EXIT_FAILURE;
    }
}

namespace {

int run_chapter10(int argc, char** argv) {
    measure::init_logging("ch10-taming-the-host");

    if (argc < 4) {
        spdlog::error("usage: ch10_taming_the_host <lane> <results-dir> <scrub-script> [python3]");
        spdlog::error("  <lane>: untuned | pin | rt | mlock | all-tamed | all");
        return EXIT_FAILURE;
    }
    const std::string lane_arg = argv[1];
    const fs::path results_dir = argv[2];
    const fs::path scrub_script = argv[3];
    const fs::path python3 = argc > 4 ? fs::path(argv[4]) : fs::path("python3");

    std::vector<ch10::Lane> lanes;
    if (lane_arg == "all") {
        lanes = ch10::all_lanes();
    } else if (const auto lane = parse_lane(lane_arg)) {
        lanes = {*lane};
    } else {
        spdlog::error("unknown lane '{}'; expected untuned | pin | rt | mlock | all-tamed | all", lane_arg);
        return EXIT_FAILURE;
    }

    const std::string profile_header = read_profile_header(std::cin);

    fs::create_directories(results_dir);
    measure::ResultsDirScrubGuard scrub_guard(results_dir, scrub_script, python3);

    const CpuPlan cpu_plan = plan_cpus();

    ch10::JitterTrialConfig config;
    config.hot_path_cpus = cpu_plan.hot_path_cpus;
    config.noise_cpus = cpu_plan.noise_cpus;

    // Optional run-scale overrides. OS jitter (a timer tick or IRQ landing on the
    // hot-path thread) is rare per iteration, so the loop must run long enough to
    // sample it: a short run shows no tail difference between lanes even when one
    // is real. CH10_ITERATIONS raises the sample count so the run spans seconds,
    // the way a cyclictest run does, and the tail becomes visible.
    if (const char* iters = std::getenv("CH10_ITERATIONS")) {
        if (const auto parsed = std::strtoull(iters, nullptr, 10); parsed > 0) {
            config.iteration_count = static_cast<std::size_t>(parsed);
        }
    }
    if (const char* workers = std::getenv("CH10_NOISE_WORKERS")) {
        if (const auto parsed = std::strtoull(workers, nullptr, 10); parsed > 0) {
            config.noise_worker_count = static_cast<std::size_t>(parsed);
        }
    }
    if (const char* burst = std::getenv("CH10_BURST")) {
        if (const auto parsed = std::strtoull(burst, nullptr, 10); parsed > 0) {
            config.burst_size = static_cast<std::size_t>(parsed);
        }
    }

    std::ofstream out(results_dir / "taming-the-host.txt", std::ios::trunc);
    out << "# Chapter 10 taming-the-host run: the scan-to-divert hot path,\n";
    out << "# measured in a tight loop against a reproducible background\n";
    out << "# noise load, with CPU affinity, SCHED_FIFO, and mlockall applied\n";
    out << "# as runtime-selectable lanes. See CLAUDE.md, \"Never change the\n";
    out << "# development host\": on an unprivileged host every tuning field\n";
    out << "# below reads applied=0 with a reason; only the in-guest run\n";
    out << "# inside a throwaway lowlat-* VM is expected to read applied=1.\n";
    out << profile_header;
    out << "iteration_count=" << config.iteration_count << '\n';
    out << "burst_size=" << config.burst_size << '\n';
    out << "realtime_priority=" << config.realtime_priority << '\n';
    out << "prefault_bytes=" << config.prefault_bytes << '\n';
    out << "noise_worker_count=" << config.noise_worker_count << '\n';

    for (const ch10::Lane lane : lanes) {
        spdlog::info("lane {}: {} iterations against {} noise workers...", ch10::to_string(lane),
                     config.iteration_count, config.noise_worker_count);
        const ch10::JitterTrialResult result = ch10::run_jitter_trial(lane, config);
        write_lane(out, result);
        spdlog::info("lane {}: p50={:.3f}us p99={:.3f}us p99.9={:.3f}us affinity_applied={} realtime_applied={} "
                     "memory_lock_applied={}",
                     ch10::to_string(lane), result.recorder.percentile(50) * 1e6,
                     result.recorder.percentile(99) * 1e6, result.recorder.percentile(99.9) * 1e6,
                     result.tuning_status.affinity.applied, result.tuning_status.realtime.applied,
                     result.tuning_status.memory_lock.applied);
    }

    spdlog::info("results written to {}", (results_dir / "taming-the-host.txt").string());
    return EXIT_SUCCESS;
}

}  // namespace
