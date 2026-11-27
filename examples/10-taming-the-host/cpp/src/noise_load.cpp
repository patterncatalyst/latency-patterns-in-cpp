#include "ch10/noise_load.hpp"

#include "ch10/tuning.hpp"

#include <cstdint>
#include <random>
#include <span>
#include <utility>

namespace ch10 {

namespace {

// Defeats the optimizer's urge to prove the churn loop's writes are dead
// (the scratch block is never read again after this call): see
// tuning.cpp's prevent_elision for the same one-line idiom, duplicated
// here rather than shared through a header for one inline-asm statement.
void prevent_elision(const void* ptr) noexcept {
    asm volatile("" : : "r"(ptr) : "memory");
}

// One churn pass: touches every byte of `block`, mixing in fresh entropy so
// the compiler cannot fold the loop into a closed-form result. This is
// cache and memory-bus pressure, not FLOPs: the jitter source this chapter
// cares about is a noisy neighbor's working set evicting the hot path's
// cache lines, not CPU-bound computation.
void churn_once(std::span<std::uint8_t> block, std::mt19937_64& rng) {
    std::uniform_int_distribution<int> byte_dist(0, 255);
    for (std::uint8_t& value : block) {
        value = static_cast<std::uint8_t>((value * 131U) ^ static_cast<unsigned>(byte_dist(rng)));
    }
    prevent_elision(block.data());
}

}  // namespace

NoiseLoad::NoiseLoad(Config config) : config_(std::move(config)) {}

NoiseLoad::~NoiseLoad() { stop(); }

void NoiseLoad::start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return;  // already running; start() is idempotent by design
    }

    workers_.reserve(config_.worker_count);
    for (std::size_t i = 0; i < config_.worker_count; ++i) {
        workers_.emplace_back([this, i](const std::stop_token& stop_token) { worker_loop(stop_token, i); });
    }
}

void NoiseLoad::stop() {
    if (workers_.empty()) {
        return;  // never started, or already stopped; stop() is idempotent
    }
    // Signal every worker before joining any of them: joining one at a time
    // without signaling the rest first would needlessly serialize each
    // worker's remaining churn behind the previous one's join.
    for (std::jthread& worker : workers_) {
        worker.request_stop();
    }
    workers_.clear();  // jthread's destructor joins
    running_.store(false, std::memory_order_release);
}

bool NoiseLoad::running() const noexcept { return running_.load(std::memory_order_acquire); }

std::uint64_t NoiseLoad::total_iterations() const noexcept {
    return total_iterations_.load(std::memory_order_relaxed);
}

void NoiseLoad::worker_loop(const std::stop_token& stop_token, std::size_t worker_index) {
    if (!config_.housekeeping_cpus.empty()) {
        const int cpu = config_.housekeeping_cpus[worker_index % config_.housekeeping_cpus.size()];
        // Best effort: unpinned noise is still noise. Unlike the hot path's
        // own tuning (see jitter_trial.hpp), this status is never surfaced
        // in the lane report; a noise worker that fails to pin still runs,
        // just possibly migrated by the scheduler.
        (void)tuning::apply_cpu_affinity(std::span(&cpu, 1));
    }

    std::vector<std::uint8_t> block(config_.churn_block_bytes);
    std::mt19937_64 rng{0xC0FFEEULL + worker_index};

    while (!stop_token.stop_requested()) {
        churn_once(block, rng);
        total_iterations_.fetch_add(1, std::memory_order_relaxed);
    }
}

}  // namespace ch10
