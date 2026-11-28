#include "ch10/tuning.hpp"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <format>
#include <new>
#include <system_error>
#include <vector>

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#endif

namespace ch10::tuning {

namespace {

// std::system_category().message() wraps the thread-safe strerror_r, never
// the shared-buffer std::strerror: apply_cpu_affinity and friends can run
// concurrently from noise-load worker threads (see noise_load.cpp), so a
// non-thread-safe errno-to-string path would be a real, if narrow, data
// race under TSan.
std::string syscall_failure(const char* syscall_name, int err) {
    return std::format("{} failed: {} (errno {})", syscall_name, std::system_category().message(err), err);
}

// Defeats the optimizer's urge to prove the prefault loop's writes are
// dead (nothing else in this translation unit reads `ptr` afterward). The
// as-if rule would otherwise let the compiler delete the whole touch, which
// would silently turn "prefault the pages" into a no-op (see Google
// Benchmark's DoNotOptimize for the same idiom; reimplemented as one line
// here rather than taking a new dependency for it, per CLAUDE.md
// "Idiomatic first").
void prevent_elision(const void* ptr) noexcept {
    asm volatile("" : : "r"(ptr) : "memory");
}

}  // namespace

TuningResult apply_cpu_affinity(std::span<const int> cpus) {
    if (cpus.empty()) {
        return TuningResult{.applied = false, .detail = "not applied: no CPUs requested"};
    }

#ifdef __linux__
    cpu_set_t cpu_set;
    CPU_ZERO(&cpu_set);
    for (const int cpu : cpus) {
        CPU_SET(cpu, &cpu_set);
    }

    const int result = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set), &cpu_set);
    if (result != 0) {
        return TuningResult{.applied = false, .detail = syscall_failure("pthread_setaffinity_np", result)};
    }
    return TuningResult{.applied = true, .detail = "ok"};
#else
    return TuningResult{.applied = false, .detail = "not applied: sched_setaffinity is Linux-only"};
#endif
}

TuningResult apply_realtime_scheduling([[maybe_unused]] int priority) {
#ifdef __linux__
    sched_param param{};
    param.sched_priority = priority;
    if (sched_setscheduler(0, SCHED_FIFO, &param) != 0) {
        const int err = errno;
        return TuningResult{.applied = false, .detail = syscall_failure("sched_setscheduler", err)};
    }
    return TuningResult{.applied = true, .detail = "ok"};
#else
    return TuningResult{.applied = false, .detail = "not applied: SCHED_FIFO is Linux-only"};
#endif
}

TuningResult apply_memory_locking(std::size_t prefault_bytes) {
#ifdef __linux__
    bool applied = true;
    std::string detail = "ok";
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) {
        const int err = errno;
        applied = false;
        detail = syscall_failure("mlockall", err);
    }
#else
    bool applied = false;
    std::string detail = "not applied: mlockall is Linux-only";
#endif

    if (prefault_bytes > 0) {
        constexpr std::size_t page_size = 4096;
        try {
            std::vector<std::uint8_t> prefault(prefault_bytes);
            for (std::size_t offset = 0; offset < prefault.size(); offset += page_size) {
                prefault[offset] = 1;
            }
            prevent_elision(prefault.data());
            if (!applied) {
                detail += "; prefault touch applied regardless (unprivileged or non-Linux, not mlocked)";
            }
        } catch (const std::bad_alloc&) {
            // A successful mlockall(MCL_FUTURE) enforces RLIMIT_MEMLOCK
            // against every later allocation too (see mlockall(2)), so a
            // prefault request larger than that limit can make this very
            // allocation fail. Degrade to "not applied" rather than let an
            // allocation failure escape this wrapper (see tuning.hpp: every
            // wrapper here returns a status, it never throws).
            applied = false;
            detail += "; prefault allocation failed (likely RLIMIT_MEMLOCK exceeded after mlockall)";
        }
    }

    return TuningResult{.applied = applied, .detail = detail};
}

}  // namespace ch10::tuning
