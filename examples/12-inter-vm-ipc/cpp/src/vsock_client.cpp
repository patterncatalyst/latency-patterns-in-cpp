#include <spdlog/spdlog.h>

#include <linux/vm_sockets.h>
#include <sys/socket.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "ch12/modes.hpp"
#include "ch12/options.hpp"
#include "ch12/parcel_record.hpp"
#include "ch12/report.hpp"
#include "ch12/socket_io.hpp"
#include "ch12/unique_fd.hpp"
#include "measure/latency_recorder.hpp"

namespace ch12 {

namespace {
using Clock = std::chrono::steady_clock;
}  // namespace

int run_vsock_client(const Options& options, const std::string& profile_header) {
    UniqueFd sock(::socket(AF_VSOCK, SOCK_STREAM, 0));
    if (!sock.valid()) {
        spdlog::error("vsock-client: socket() failed: {}", std::strerror(errno));
        return EXIT_FAILURE;
    }

    sockaddr_vm addr{};
    addr.svm_family = static_cast<decltype(addr.svm_family)>(AF_VSOCK);
    addr.svm_port = options.port;
    addr.svm_cid = options.cid;
    if (::connect(sock.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) !=  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        0) {
        spdlog::error("vsock-client: connect(cid={}, port={}) failed: {}", options.cid, options.port,
                      std::strerror(errno));
        return EXIT_FAILURE;
    }
    spdlog::info("vsock-client: connected to cid={} port={}", options.cid, options.port);

    measure::LatencyRecorder recorder;
    std::uint64_t protocol_errors = 0;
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

        if (!write_full(sock.get(), send_buf)) {
            spdlog::error("vsock-client: write failed at seq={}: {}", seq, std::strerror(errno));
            return EXIT_FAILURE;
        }
        if (!read_full(sock.get(), recv_buf)) {
            spdlog::error("vsock-client: read failed at seq={} (peer closed?)", seq);
            return EXIT_FAILURE;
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
        .transport = "vsock",
        .profile_header = profile_header,
        .options = options,
        .protocol_errors = protocol_errors,
        .extra_fields = {{"cid", std::to_string(options.cid)}, {"port", std::to_string(options.port)}},
    };
    write_report(std::cout, report, recorder);
    return EXIT_SUCCESS;
}

}  // namespace ch12
