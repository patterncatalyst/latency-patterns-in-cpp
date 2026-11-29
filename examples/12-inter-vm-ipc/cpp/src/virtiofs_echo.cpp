#include <spdlog/spdlog.h>

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "ch12/modes.hpp"
#include "ch12/options.hpp"
#include "ch12/parcel_record.hpp"

namespace ch12 {

namespace {
namespace fs = std::filesystem;
}  // namespace

int run_virtiofs_echo(const Options& options) {
    if (!options.dir) {
        spdlog::error("virtiofs-echo: --dir <shared-directory> is required");
        return EXIT_FAILURE;
    }
    const fs::path request_path = *options.dir / "request.bin";
    const fs::path response_path = *options.dir / "response.bin";
    const fs::path response_tmp_path = *options.dir / ("response." + std::to_string(::getpid()) + ".tmp");

    const std::size_t wire_bytes = wire_record_bytes(options.record_bytes);
    std::vector<std::byte> buf(wire_bytes);
    const std::uint64_t total = options.total_round_trips();
    std::uint64_t handled = 0;
    // The seq this responder is waiting for next. Rejecting any other seq
    // (lower: the client hasn't republished since the last answer yet;
    // higher: should never happen in this ping-pong protocol) is what lets
    // a single fixed-name request file stand in for a per-iteration one.
    std::uint64_t expected_seq = 0;

    while (handled < total) {
        std::ifstream in(request_path, std::ios::binary);
        if (!in) {
            continue;  // not published yet
        }
        in.read(reinterpret_cast<char*>(buf.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                static_cast<std::streamsize>(buf.size()));
        if (in.gcount() != static_cast<std::streamsize>(buf.size())) {
            continue;  // caught mid-rename; retry
        }
        const ParcelRecord request = decode_record(buf);
        if (request.seq != expected_seq) {
            continue;  // stale read of the previous request
        }

        {
            std::ofstream out(response_tmp_path, std::ios::binary | std::ios::trunc);
            if (!out) {
                spdlog::error("virtiofs-echo: failed to open {} for write", response_tmp_path.string());
                return EXIT_FAILURE;
            }
            out.write(reinterpret_cast<const char*>(buf.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                      static_cast<std::streamsize>(buf.size()));
        }
        std::error_code error_code;
        fs::rename(response_tmp_path, response_path, error_code);
        if (error_code) {
            spdlog::error("virtiofs-echo: rename to {} failed: {}", response_path.string(), error_code.message());
            return EXIT_FAILURE;
        }

        ++expected_seq;
        ++handled;
    }
    spdlog::info("virtiofs-echo: handled {} records", handled);
    return EXIT_SUCCESS;
}

}  // namespace ch12
