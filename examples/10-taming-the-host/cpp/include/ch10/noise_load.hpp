#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

namespace ch10 {

// A reproducible background jitter source: a fixed number of std::jthread
// workers churning cache and memory-bus traffic on the configured
// "housekeeping" CPUs, the cores a tamed lane does not reserve for the hot
// path (see CLAUDE.md, "Never change the development host": CPU isolation
// is a guest boot parameter this repo's scripts never set, so on an
// unprivileged host every CPU is "housekeeping" and the affinity pinning
// below degrades to "not applied" the same way the lane's own tuning does;
// see tuning.hpp).
//
// THREAD-SAFETY: workers_ is declared LAST, after every other member this
// class owns. jthread's destructor calls request_stop() then join(); with
// workers_ last, that join always runs before config_ and the counters are
// destroyed, so a worker can never touch a member that has already been
// torn down. (A prior chapter shipped a heap-use-after-free from getting
// this ordering backwards; it only showed under TSan/ASan, which is why
// this chapter's test suite loops the lifecycle test under TSan.)
class NoiseLoad {
public:
    struct Config {
        std::size_t worker_count = 2;
        std::vector<int> housekeeping_cpus;      // empty = no pinning attempted
        std::size_t churn_block_bytes = std::size_t{64} * 1024;  // per-iteration working-set size
    };

    explicit NoiseLoad(Config config);
    ~NoiseLoad();  // stops workers if start() was ever called (RAII; see stop())

    NoiseLoad(const NoiseLoad&) = delete;
    NoiseLoad& operator=(const NoiseLoad&) = delete;
    NoiseLoad(NoiseLoad&&) = delete;
    NoiseLoad& operator=(NoiseLoad&&) = delete;

    // Starts config.worker_count jthreads churning CPU. Idempotent: calling
    // start() while already running is a no-op, so a trial runner never has
    // to track whether it already started the load.
    void start();

    // Cooperatively stops every worker (std::stop_token, no condition
    // variable to signal) and joins them. Idempotent and safe to skip:
    // ~NoiseLoad() calls it too.
    void stop();

    [[nodiscard]] bool running() const noexcept;

    // Total churn iterations completed across every worker since start().
    // A liveness check for the GoogleTest suite ("ran for a bit, so this is
    // > 0"), never a reported measurement (see CLAUDE.md, "Measurement
    // discipline": this number does not appear in results/).
    [[nodiscard]] std::uint64_t total_iterations() const noexcept;

private:
    void worker_loop(const std::stop_token& stop_token, std::size_t worker_index);

    Config config_;
    std::atomic<bool> running_{false};
    std::atomic<std::uint64_t> total_iterations_{0};
    std::vector<std::jthread> workers_;  // LAST on purpose; see class comment
};

}  // namespace ch10
