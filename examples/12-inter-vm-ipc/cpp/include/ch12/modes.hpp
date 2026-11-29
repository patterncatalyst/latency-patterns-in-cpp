#pragma once

#include <string>

#include "ch12/options.hpp"

namespace ch12 {

// Each function mirrors one ipc_bench <mode> (see options.hpp for the full
// flag/env contract). `profile_header` is whatever main() already drained
// from stdin before dispatch (see src/main.cpp): client modes fold it into
// the results block they emit on stdout (see report.hpp); echo modes don't
// take one, since they never emit a results block of their own, only log
// lines, and run until they have handled options.total_round_trips()
// records.
int run_ivshmem_client(const Options& options, const std::string& profile_header);
int run_ivshmem_echo(const Options& options);
int run_vsock_client(const Options& options, const std::string& profile_header);
int run_vsock_echo(const Options& options);
int run_virtiofs_client(const Options& options, const std::string& profile_header);
int run_virtiofs_echo(const Options& options);

}  // namespace ch12
