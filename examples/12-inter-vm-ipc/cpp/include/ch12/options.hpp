#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace ch12 {

// ipc_bench <mode> [--dir <path>] [--cid <n>] [--port <n>]
//
// <mode> is one of: ivshmem-client, ivshmem-echo, vsock-client, vsock-echo,
// virtiofs-client, virtiofs-echo (see ch12/modes.hpp).
//
//   --dir <path>   shared directory for virtiofs-client/virtiofs-echo;
//                  required by both, ignored by every other mode.
//   --cid <n>      AF_VSOCK peer CID for vsock-client (default 2,
//                  VMADDR_CID_HOST); ignored by every other mode.
//   --port <n>     AF_VSOCK port for vsock-client/vsock-echo (default
//                  9999); ignored by every other mode.
//
// Env overrides (every mode):
//   IPC_ITERATIONS    measured round trips after warmup (default 50000).
//   IPC_WARMUP        unmeasured round trips before the measured ones
//                     (default 1000). Client and echo both run
//                     IPC_WARMUP + IPC_ITERATIONS total round trips, so
//                     neither side stops while the other is still sending.
//   IPC_RECORD_BYTES  payload bytes per record, on top of the 16-byte
//                     seq + client-stamp header (default 64, the
//                     AuditRecord-sized payload).
struct Options {
    std::string mode;
    std::optional<std::filesystem::path> dir;
    unsigned cid = 2;
    unsigned port = 9999;
    std::uint64_t iterations = 50000;
    std::uint64_t warmup = 1000;
    std::uint64_t record_bytes = 64;

    [[nodiscard]] std::uint64_t total_round_trips() const noexcept { return iterations + warmup; }
};

// Parses argv[2..argc) (argv[1], the mode, is read by the caller first and
// passed in as `mode`) plus the IPC_* environment overrides above.
[[nodiscard]] Options parse_options(const std::string& mode, int argc, char** argv);

}  // namespace ch12
