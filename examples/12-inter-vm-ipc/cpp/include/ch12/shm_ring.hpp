#pragma once

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <span>

namespace ch12 {

// A single-producer/single-consumer ring of fixed-size byte slots, laid out
// over caller-supplied memory rather than owning a std::array member, so
// the same ordering discipline as ch05::SpscRingQueue (see
// examples/05-wait-free-sync/cpp/include/ch05/spsc_ring_queue.hpp) works
// whether that memory is a heap buffer in one process (the GoogleTest in
// tests/shm_ring_test.cpp) or the other side's half of an mmap'd ivshmem
// BAR (ipc_bench's ivshmem-client/ivshmem-echo modes; see
// ch12/ivshmem_region.hpp). Slot size is a runtime value (IPC_RECORD_BYTES
// varies per run) rather than a template parameter, unlike ch05's
// SpscRingQueue<T, Capacity>, since both ends of an ivshmem link have to
// agree on it out of band before either one touches the region.
//
// head_ and tail_ are std::atomic<std::uint32_t>, placed at fixed byte
// offsets within the caller's span via placement-new, each on its own
// cache line so the producer writing tail_ and the consumer writing head_
// never invalidate each other's line (see ch05's spsc_ring_queue.hpp for
// the same reasoning with alignas). Whichever side lays out a fresh region
// constructs with `initialize = true`, which placement-news both atomics
// to zero; a peer attaching to an already-initialized region
// (`initialize = false`) only reinterprets the same offsets, through
// std::launder, since the objects already exist there (see
// ch12/ivshmem_region.hpp's IvshmemRegion::initialize/attach for how the
// two sides agree on which one does which).
class ShmRing {
public:
    static constexpr std::size_t head_offset = 0;
    static constexpr std::size_t tail_offset = std::hardware_destructive_interference_size;
    static constexpr std::size_t slots_offset = 2 * std::hardware_destructive_interference_size;

    // Total bytes this ring needs for `slot_count` slots of `slot_bytes`
    // each. `slot_count` must be a power of two, at least 2: one slot stays
    // empty so head == tail can mean "empty" without a separate counter,
    // exactly as in ch05::SpscRingQueue.
    [[nodiscard]] static constexpr std::size_t required_bytes(std::size_t slot_bytes,
                                                               std::size_t slot_count) noexcept {
        return slots_offset + (slot_bytes * slot_count);
    }

    ShmRing(std::span<std::byte> region, std::size_t slot_bytes, std::size_t slot_count, bool initialize)
        : region_(region),
          slot_bytes_(slot_bytes),
          slot_count_(slot_count),
          mask_(static_cast<std::uint32_t>(slot_count - 1)) {
        assert(slot_count >= 2 && (slot_count & (slot_count - 1)) == 0 &&
               "slot_count must be a power of two, at least 2");
        assert(region_.size() >= required_bytes(slot_bytes, slot_count) && "region too small for this ring layout");
        if (initialize) {
            // NOLINTBEGIN(cppcoreguidelines-owning-memory) - placement new
            // never allocates; it constructs into memory this ShmRing does
            // not own (the caller's span), so there is no ownership to
            // transfer into head_/tail_ here.
            head_ = new (static_cast<void*>(region_.data() + head_offset)) std::atomic<std::uint32_t>(0);
            tail_ = new (static_cast<void*>(region_.data() + tail_offset)) std::atomic<std::uint32_t>(0);
            // NOLINTEND(cppcoreguidelines-owning-memory)
            std::memset(region_.data() + slots_offset, 0, slot_bytes_ * slot_count_);
        } else {
            // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast) - a
            // peer's placement-new already created the std::atomic objects
            // at these offsets (see the `initialize` branch above, run by
            // whichever side got there first); std::launder recovers typed
            // pointers to them, which this cast is how C++ expresses.
            head_ = std::launder(reinterpret_cast<std::atomic<std::uint32_t>*>(region_.data() + head_offset));
            tail_ = std::launder(reinterpret_cast<std::atomic<std::uint32_t>*>(region_.data() + tail_offset));
            // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
        }
    }

    // Producer-only. Returns false if the ring is full; never blocks, never
    // loops internally. The caller decides whether to retry or give up.
    bool try_push(std::span<const std::byte> record) noexcept {
        const std::uint32_t tail = tail_->load(std::memory_order_relaxed);
        const std::uint32_t next = advance(tail);
        // Acquire: pairs with the consumer's release store to head_ below.
        // Seeing the consumer's latest head_ here makes every slot it has
        // already vacated safe to overwrite (see ch05's spsc_ring_queue.hpp
        // for the identical pairing).
        if (next == head_->load(std::memory_order_acquire)) {
            return false;  // full
        }
        std::memcpy(slot(tail), record.data(), std::min(record.size(), slot_bytes_));
        // Release: publishes the slot write above to a consumer that
        // acquire-loads this new tail_ value.
        tail_->store(next, std::memory_order_release);
        return true;
    }

    // Consumer-only. Returns false if the ring is empty; never blocks,
    // never spins internally.
    bool try_pop(std::span<std::byte> out) noexcept {
        const std::uint32_t head = head_->load(std::memory_order_relaxed);
        // Acquire: pairs with the producer's release store to tail_ above.
        if (head == tail_->load(std::memory_order_acquire)) {
            return false;  // empty
        }
        std::memcpy(out.data(), slot(head), std::min(out.size(), slot_bytes_));
        // Release: publishes "this slot is free again" to the producer's
        // next acquire-load of head_.
        head_->store(advance(head), std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t slot_bytes() const noexcept { return slot_bytes_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return slot_count_ - 1; }

private:
    [[nodiscard]] std::byte* slot(std::uint32_t index) noexcept {
        return region_.data() + slots_offset + (static_cast<std::size_t>(index) * slot_bytes_);
    }

    [[nodiscard]] std::uint32_t advance(std::uint32_t index) const noexcept { return (index + 1) & mask_; }

    std::span<std::byte> region_;
    std::size_t slot_bytes_;
    std::size_t slot_count_;
    std::uint32_t mask_;
    std::atomic<std::uint32_t>* head_ = nullptr;
    std::atomic<std::uint32_t>* tail_ = nullptr;
};

}  // namespace ch12
