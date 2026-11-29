#pragma once

#include <cstdint>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

#include "ch12/options.hpp"
#include "measure/latency_recorder.hpp"

namespace ch12 {

// One chapter-12 results block, emitted to stdout in the same shape every
// other chapter's results file uses (see
// examples/05-wait-free-sync/cpp/src/main.cpp,
// examples/10-taming-the-host/cpp/src/main.cpp): a "# ..." comment header,
// the piped-in profile_label=/cpu_class=/.../virt= block (see
// scripts/profile.sh), run metadata as key=value lines, then percentiles
// plus a histogram, never a mean (see CLAUDE.md, "Measurement discipline").
struct RunReport {
    std::string transport;  // "ivshmem" | "vsock" | "virtiofs"; also the results key prefix
    std::string profile_header;
    Options options;
    std::uint64_t protocol_errors = 0;
    std::vector<std::pair<std::string, std::string>> extra_fields;  // mode-specific, e.g. "cid", "port", "dir"
};

// Writes `report`'s header and metadata, then `<transport>_rtt_p50_us` /
// `_p99_us` / `_p999_us` (the round trip actually timed on the client's own
// steady_clock) and `<transport>_one_way_p50_us` / `_p99_us` / `_p999_us`
// (that same round trip's percentiles halved, labelled separately: one-way
// latency is never measured directly here, only reported as RTT/2), then a
// histogram over the round-trip samples. Writes nothing past
// `<transport>_sample_count` if the recorder is empty.
void write_report(std::ostream& out, const RunReport& report, const measure::LatencyRecorder& rtt_recorder);

}  // namespace ch12
