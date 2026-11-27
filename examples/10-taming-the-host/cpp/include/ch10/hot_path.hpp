#pragma once

#include <chrono>
#include <memory>

#include "line_simulator/line_simulator.hpp"
#include "line_simulator/scan_to_divert_probe.hpp"

namespace ch10 {

// One scan-to-divert iteration (see CLAUDE.md, "The spine"): the frozen
// line-simulator's single-parcel pass, timed sense -> act through
// ScanToDivertProbe, the same hook Ch0's baseline measures (see
// examples/00-running-example/cpp/include/ch00/recording_probe.hpp). This
// chapter reuses that interface unmodified rather than reimplementing the
// stage's work: the workload under test is the frozen spine, only the host
// taming applied around it is chapter-specific (see CLAUDE.md, "Never
// change the development host").
class HotPath {
public:
    // The house default line config (see line_simulator.hpp), pinned to
    // parcel_count = 1: jitter_trial drives this repeatedly in its own
    // tight loop rather than asking LineSimulator::run() to iterate many
    // parcels itself, so a lane's tuning and the background noise load can
    // sit around each single pass (see jitter_trial.hpp).
    [[nodiscard]] static line_simulator::LineConfig default_config();

    explicit HotPath(line_simulator::LineConfig config = default_config());

    // Runs the one configured parcel through every stage once and returns
    // its sense-to-act span, in seconds, ready for
    // measure::LatencyRecorder::record(). Each call is independent: run()
    // reseeds its own RNG from config every time (see line_simulator.cpp),
    // so repeated calls are the line's ordinary single-parcel behavior, not
    // a hand-rolled shortcut around it.
    [[nodiscard]] std::chrono::duration<double> run_iteration();

private:
    // Adapts the three sense/decide/act callbacks to a single stored span;
    // see ch00::RecordingProbe for the same adapter shape against a
    // LatencyRecorder directly. This chapter keeps HotPath free of the
    // measurement harness type so jitter_trial owns the one
    // LatencyRecorder a lane accumulates into across many iterations.
    class SpanProbe : public line_simulator::ScanToDivertProbe {
    public:
        void on_sense(const line_simulator::Parcel& parcel, line_simulator::Clock::time_point at) override;
        void on_decide(const line_simulator::Parcel& parcel, line_simulator::Clock::time_point at) override;
        void on_act(const line_simulator::Parcel& parcel, line_simulator::Clock::time_point at) override;

        [[nodiscard]] line_simulator::Clock::duration span() const noexcept { return span_; }

    private:
        line_simulator::Clock::time_point sense_at_;
        line_simulator::Clock::duration span_{};
    };

    line_simulator::LineSimulator sim_;
    std::shared_ptr<SpanProbe> probe_;
};

}  // namespace ch10
