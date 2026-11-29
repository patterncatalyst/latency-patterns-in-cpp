#include <spdlog/spdlog.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "ch12/ivshmem_device.hpp"
#include "ch12/ivshmem_region.hpp"
#include "ch12/modes.hpp"
#include "ch12/parcel_record.hpp"
#include "ch12/report.hpp"
#include "measure/latency_recorder.hpp"

namespace ch12 {

namespace {

using Clock = std::chrono::steady_clock;

// How long the client waits for ivshmem-echo to publish `ready` (see
// IvshmemRegion::attach) before giving up. The two sides start as separate
// qemu guest processes with no synchronization beyond that flag, so a
// generous timeout is cheap insurance against a lab script that starts the
// client a moment ahead of the echo responder.
constexpr auto ready_timeout = std::chrono::seconds(30);

// Each round trip waits on a busy spin, not a blocking read, so an echo
// responder that never answers (crashed, or never started) would spin
// forever without this bound. 5 seconds is generous for a transport this
// chapter otherwise expects to measure in microseconds.
constexpr auto round_trip_timeout = std::chrono::seconds(5);

}  // namespace

int run_ivshmem_client(const Options& options, const std::string& profile_header) {
    IvshmemDevice device;
    spdlog::info("ivshmem-client: mapped {} ({} bytes)", device.sysfs_path().string(), device.bar().size());

    IvshmemRegion region = IvshmemRegion::attach(device.bar(), ready_timeout);
    spdlog::info("ivshmem-client: echo responder ready");

    measure::LatencyRecorder recorder;
    std::uint64_t protocol_errors = 0;
    std::vector<std::byte> send_buf(wire_record_bytes(options.record_bytes));
    std::vector<std::byte> recv_buf(wire_record_bytes(options.record_bytes));

    const std::uint64_t total = options.total_round_trips();
    for (std::uint64_t seq = 0; seq < total; ++seq) {
        const auto t0 = Clock::now();
        const ParcelRecord request{
            .seq = seq,
            .client_stamp_ns = static_cast<std::uint64_t>(t0.time_since_epoch().count()),
        };
        encode_record(send_buf, request);

        const auto push_deadline = Clock::now() + round_trip_timeout;
        while (!region.request_ring().try_push(send_buf)) {
            if (Clock::now() > push_deadline) {
                spdlog::error("ivshmem-client: timed out pushing seq={} (request ring stayed full)", seq);
                return EXIT_FAILURE;
            }
        }

        const auto pop_deadline = Clock::now() + round_trip_timeout;
        while (!region.response_ring().try_pop(recv_buf)) {
            if (Clock::now() > pop_deadline) {
                spdlog::error("ivshmem-client: timed out waiting for the echo on seq={}", seq);
                return EXIT_FAILURE;
            }
        }
        const auto t1 = Clock::now();

        const ParcelRecord response = decode_record(recv_buf);
        if (response.seq != seq) {
            ++protocol_errors;
        }
        const Clock::time_point sent_at{Clock::duration{static_cast<Clock::rep>(response.client_stamp_ns)}};
        const std::chrono::duration<double> rtt = t1 - sent_at;
        if (seq >= options.warmup) {
            recorder.record(rtt);
        }
    }

    const RunReport report{
        .transport = "ivshmem",
        .profile_header = profile_header,
        .options = options,
        .protocol_errors = protocol_errors,
        .extra_fields = {{"device", device.sysfs_path().string()}},
    };
    write_report(std::cout, report, recorder);
    return EXIT_SUCCESS;
}

}  // namespace ch12
