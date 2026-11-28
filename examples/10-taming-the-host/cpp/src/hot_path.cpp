#include "ch10/hot_path.hpp"

#include <algorithm>

namespace ch10 {

void HotPath::SpanProbe::on_sense(const line_simulator::Parcel& /*parcel*/,
                                   line_simulator::Clock::time_point at) {
    sense_at_ = at;
}

void HotPath::SpanProbe::on_decide(const line_simulator::Parcel& /*parcel*/,
                                    line_simulator::Clock::time_point /*at*/) {
    // Intentionally not recorded: the spine metric is the full sense-to-act
    // span (see CLAUDE.md, "The spine"), same as ch00::RecordingProbe.
}

void HotPath::SpanProbe::on_act(const line_simulator::Parcel& /*parcel*/, line_simulator::Clock::time_point at) {
    span_ = at - sense_at_;
}

line_simulator::LineConfig HotPath::default_config() {
    line_simulator::LineConfig config;
    config.parcel_count = 1;
    return config;
}

HotPath::HotPath(line_simulator::LineConfig config, std::size_t burst_size)
    : sim_(config), probe_(std::make_shared<SpanProbe>()), burst_size_(std::max<std::size_t>(1, burst_size)) {
    sim_.set_scan_to_divert_probe(probe_);
}

std::chrono::duration<double> HotPath::run_iteration() {
    // Time the wall-clock span to clear a burst of burst_size_ scan-to-divert
    // passes back to back. A single pass is sub-microsecond, far shorter than a
    // scheduler tick, so host jitter almost never lands inside one and a per-pass
    // measurement stays flat whatever tuning is applied. A burst is long enough
    // (hundreds of passes) that a timer tick, an IRQ, or a context switch can
    // land inside the measured span, so the burst's tail is where CPU isolation,
    // pinning, SCHED_FIFO, and mlock actually show. This is the realistic unit on
    // a sortation line too: parcels arrive in bursts, not one at a time.
    const auto start = line_simulator::Clock::now();
    for (std::size_t i = 0; i < burst_size_; ++i) {
        sim_.run();
    }
    return line_simulator::Clock::now() - start;
}

}  // namespace ch10
