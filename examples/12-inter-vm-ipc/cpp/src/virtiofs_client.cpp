#include <spdlog/spdlog.h>

#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "ch12/modes.hpp"
#include "ch12/options.hpp"
#include "ch12/parcel_record.hpp"
#include "ch12/report.hpp"
#include "measure/latency_recorder.hpp"

namespace ch12 {

namespace {

using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;

// The client never has more than one outstanding round trip, so one shared
// file per direction (not one file per seq) is enough: the echo responder
// always knows exactly which seq it is looking at next. How long the
// client polls for the matching response before giving up, so an echo
// responder that never started doesn't spin this loop forever.
constexpr auto poll_timeout = std::chrono::seconds(5);

void atomic_write(const fs::path& final_path, std::span<const std::byte> bytes) {
    const fs::path tmp_path = final_path.string() + "." + std::to_string(::getpid()) + ".tmp";
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            throw std::runtime_error("virtiofs: failed to open " + tmp_path.string() + " for write");
        }
        out.write(reinterpret_cast<const char*>(bytes.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                  static_cast<std::streamsize>(bytes.size()));
    }
    std::error_code error_code;
    fs::rename(tmp_path, final_path, error_code);
    if (error_code) {
        throw std::runtime_error("virtiofs: rename " + tmp_path.string() + " -> " + final_path.string() +
                                  " failed: " + error_code.message());
    }
}

// False means "not published yet" (missing file) or "caught mid-rename"
// (short read); both are routine states in a poll loop, never errors.
bool try_read(const fs::path& path, std::span<std::byte> out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    in.read(reinterpret_cast<char*>(out.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            static_cast<std::streamsize>(out.size()));
    return in.gcount() == static_cast<std::streamsize>(out.size());
}

}  // namespace

int run_virtiofs_client(const Options& options, const std::string& profile_header) {
    if (!options.dir) {
        spdlog::error("virtiofs-client: --dir <shared-directory> is required");
        return EXIT_FAILURE;
    }
    const fs::path request_path = *options.dir / "request.bin";
    const fs::path response_path = *options.dir / "response.bin";

    measure::LatencyRecorder recorder;
    const std::size_t wire_bytes = wire_record_bytes(options.record_bytes);
    std::vector<std::byte> send_buf(wire_bytes);
    std::vector<std::byte> recv_buf(wire_bytes);

    const std::uint64_t total = options.total_round_trips();
    for (std::uint64_t seq = 0; seq < total; ++seq) {
        const auto t0 = Clock::now();
        const ParcelRecord request{
            .seq = seq,
            .client_stamp_ns = static_cast<std::uint64_t>(t0.time_since_epoch().count()),
        };
        encode_record(send_buf, request);
        atomic_write(request_path, send_buf);

        const auto deadline = Clock::now() + poll_timeout;
        ParcelRecord response{};
        for (;;) {
            if (try_read(response_path, recv_buf)) {
                response = decode_record(recv_buf);
                if (response.seq == seq) {
                    break;
                }
            }
            if (Clock::now() > deadline) {
                spdlog::error("virtiofs-client: timed out waiting for the response to seq={}", seq);
                return EXIT_FAILURE;
            }
        }
        const auto t1 = Clock::now();

        const Clock::time_point sent_at{Clock::duration{static_cast<Clock::rep>(response.client_stamp_ns)}};
        const std::chrono::duration<double> rtt = t1 - sent_at;
        if (seq >= options.warmup) {
            recorder.record(rtt);
        }
    }

    // Polling by seq match (rather than any-response-wins) means a stale or
    // out-of-order response is never mistaken for this iteration's answer,
    // so there is no mismatch to count here the way the socket-based modes
    // count one (see report.hpp's protocol_errors).
    const RunReport report{
        .transport = "virtiofs",
        .profile_header = profile_header,
        .options = options,
        .protocol_errors = 0,
        .extra_fields = {{"dir", options.dir->string()}},
    };
    write_report(std::cout, report, recorder);
    return EXIT_SUCCESS;
}

}  // namespace ch12
