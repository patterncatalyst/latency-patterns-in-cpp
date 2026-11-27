#include "ch10/hot_path.hpp"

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

HotPath::HotPath(line_simulator::LineConfig config) : sim_(config), probe_(std::make_shared<SpanProbe>()) {
    sim_.set_scan_to_divert_probe(probe_);
}

std::chrono::duration<double> HotPath::run_iteration() {
    sim_.run();
    return probe_->span();
}

}  // namespace ch10
