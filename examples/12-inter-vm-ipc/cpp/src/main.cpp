// examples/12-inter-vm-ipc/cpp/src/main.cpp
//
// Chapter 12 appendix: three ways to move a fixed-size parcel handoff
// record between two qemu guests, each timed as a round trip on the
// client's own steady_clock (see CLAUDE.md, "Measurement discipline": no
// cross-machine clock skew). A feasibility spike proved the ivshmem path
// works before this harness got built around it (see CLAUDE.md, "Run the
// premise probe before building a lane"): two qemu guests sharing an
// ivshmem-plain PCI device (vendor 0x1af4, device 0x1110) both mmap its
// BAR2 and see each other's writes.
//
// Usage: ipc_bench <mode> [--dir <path>] [--cid <n>] [--port <n>]
//   <mode>: ivshmem-client | ivshmem-echo | vsock-client | vsock-echo |
//           virtiofs-client | virtiofs-echo
//   See ch12/options.hpp for the full flag and IPC_* environment contract.
//
// Every mode drains stdin first, the same contract as every prior
// chapter's example (see ch05's/ch10's main.cpp): pipe scripts/profile.sh's
// output in for a labelled client run, or redirect from /dev/null for an
// echo responder with nothing to pipe.
//
// The two-guest run itself (ivshmem/vsock/virtiofs end to end) happens in
// a separate lab this repo does not drive; this binary only has to build
// and link, and its ring logic has to pass tests/shm_ring_test.cpp,
// including under TSan, without ever needing a VM.
#include <spdlog/spdlog.h>

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

#include "ch12/modes.hpp"
#include "ch12/options.hpp"
#include "measure/logging.hpp"

namespace {

std::string read_profile_header(std::istream& in) {
    std::ostringstream header;
    std::string line;
    while (std::getline(in, line)) {
        header << line << '\n';
    }
    return header.str();
}

int run_ch12(int argc, char** argv) {
    if (argc < 2) {
        spdlog::error("usage: ipc_bench <mode> [--dir <path>] [--cid <n>] [--port <n>]");
        spdlog::error("  <mode>: ivshmem-client | ivshmem-echo | vsock-client | vsock-echo | "
                       "virtiofs-client | virtiofs-echo");
        return EXIT_FAILURE;
    }
    const std::string mode = argv[1];
    const ch12::Options options = ch12::parse_options(mode, argc, argv);
    const std::string profile_header = read_profile_header(std::cin);

    if (mode == "ivshmem-client") {
        return ch12::run_ivshmem_client(options, profile_header);
    }
    if (mode == "ivshmem-echo") {
        return ch12::run_ivshmem_echo(options);
    }
    if (mode == "vsock-client") {
        return ch12::run_vsock_client(options, profile_header);
    }
    if (mode == "vsock-echo") {
        return ch12::run_vsock_echo(options);
    }
    if (mode == "virtiofs-client") {
        return ch12::run_virtiofs_client(options, profile_header);
    }
    if (mode == "virtiofs-echo") {
        return ch12::run_virtiofs_echo(options);
    }
    spdlog::error("unknown mode '{}'; see usage", mode);
    return EXIT_FAILURE;
}

}  // namespace

int main(int argc, char** argv) {
    measure::init_logging("ch12-inter-vm-ipc");
    // No mode's work can throw past its own loop (ivshmem/vsock timeouts
    // and parse errors surface as std::runtime_error), but main() itself
    // must not let one escape uncaught, same discipline as ch10's main().
    try {
        return run_ch12(argc, argv);
    } catch (const std::exception& error) {
        spdlog::error("ipc_bench: {}", error.what());
        return EXIT_FAILURE;
    }
}
