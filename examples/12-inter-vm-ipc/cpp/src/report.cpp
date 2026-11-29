#include "ch12/report.hpp"

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <string>

namespace ch12 {

namespace {

using measure::Histogram;
using measure::LatencyRecorder;

// Same ASCII histogram renderer every prior chapter's example uses (see
// ch05's/ch10's main.cpp); kept chapter-local rather than moved into
// examples/_lib, matching their precedent.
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

}  // namespace

void write_report(std::ostream& out, const RunReport& report, const LatencyRecorder& rtt_recorder) {
    const std::string& prefix = report.transport;

    out << "# Chapter 12 inter-vm-ipc " << prefix << " run: one parcel handoff\n";
    out << "# record round trip per iteration, timed on this client's own\n";
    out << "# steady_clock (so no cross-machine clock skew enters the\n";
    out << "# number). " << prefix << "_one_way_* below is " << prefix << "_rtt_*/2, reported\n";
    out << "# separately and labelled: only the round trip is ever actually\n";
    out << "# measured.\n";
    out << report.profile_header;
    out << "transport=" << prefix << '\n';
    out << "record_bytes=" << report.options.record_bytes << '\n';
    out << "iteration_count=" << report.options.iterations << '\n';
    out << "warmup_count=" << report.options.warmup << '\n';
    out << "protocol_errors=" << report.protocol_errors << '\n';
    for (const auto& [key, value] : report.extra_fields) {
        out << key << "=" << value << '\n';
    }

    out << prefix << "_sample_count=" << rtt_recorder.sample_count() << '\n';
    if (rtt_recorder.sample_count() == 0) {
        return;
    }
    const double p50_us = rtt_recorder.percentile(50) * 1e6;
    const double p99_us = rtt_recorder.percentile(99) * 1e6;
    const double p999_us = rtt_recorder.percentile(99.9) * 1e6;
    out << std::fixed << std::setprecision(3);
    out << prefix << "_rtt_p50_us=" << p50_us << '\n';
    out << prefix << "_rtt_p99_us=" << p99_us << '\n';
    out << prefix << "_rtt_p999_us=" << p999_us << '\n';
    out << prefix << "_one_way_p50_us=" << (p50_us / 2.0) << '\n';
    out << prefix << "_one_way_p99_us=" << (p99_us / 2.0) << '\n';
    out << prefix << "_one_way_p999_us=" << (p999_us / 2.0) << '\n';
    out << "# " << prefix << " rtt histogram (bucket range in microseconds, count, bar)\n";
    out << render_histogram(rtt_recorder.histogram());
}

}  // namespace ch12
