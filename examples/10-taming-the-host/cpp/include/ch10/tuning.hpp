#pragma once

#include <cstddef>
#include <span>
#include <string>

namespace ch10::tuning {

// Every wrapper below returns a status instead of throwing or aborting (see
// CLAUDE.md, "Never change the development host": this repo's scripts and
// examples run entirely as an unprivileged user on the host, so
// SCHED_FIFO, mlockall, and sometimes even sched_setaffinity come back
// EPERM/ENOSYS here). "Not applied, with a reason" is the expected,
// testable outcome on this host; the in-guest run under
// lgtm-systems-programming's throwaway `lowlat-*` VM is the only place
// these are expected to actually apply. A lane report always carries this
// status, so the chapter is honest about which techniques actually took
// effect on whatever machine produced the numbers.
struct TuningResult {
    bool applied = false;
    std::string detail;  // what happened: "ok", or the syscall + reason
};

// Pins the calling thread to the given CPU set (pthread_setaffinity_np,
// which wraps sched_setaffinity for the calling thread). An empty CPU list
// is a deliberate, successful no-op ("not applied: no CPUs requested"), not
// an error: the caller asked for no pinning.
[[nodiscard]] TuningResult apply_cpu_affinity(std::span<const int> cpus);

// Raises the calling thread to SCHED_FIFO at the given priority (1..99;
// see sched(7)). Requires CAP_SYS_NICE or root; degrades to "not applied"
// otherwise rather than leaving the thread in an unknown scheduling state.
[[nodiscard]] TuningResult apply_realtime_scheduling(int priority);

// Locks the process's current and future memory (mlockall(MCL_CURRENT |
// MCL_FUTURE)) and prefaults prefault_bytes of heap so the measured loop's
// first touch of that memory never takes a page fault. Requires
// CAP_IPC_LOCK or a sufficient RLIMIT_MEMLOCK for the lock itself to
// apply; the prefault touch is plain userspace writes, never privileged,
// so it always runs and always helps a little, even when the lock is
// denied (noted in the detail string so the lane report stays honest about
// what is and is not actually locked).
[[nodiscard]] TuningResult apply_memory_locking(std::size_t prefault_bytes);

}  // namespace ch10::tuning
