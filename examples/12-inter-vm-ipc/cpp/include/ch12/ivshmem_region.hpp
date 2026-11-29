#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>

#include "ch12/shm_ring.hpp"

namespace ch12 {

// Lays two ShmRings over one mmap'd ivshmem-plain BAR2 (see
// ch12/ivshmem_device.hpp): [ready flag, one cache line][metadata, one
// cache line][request ring: client -> echo][response ring: echo ->
// client]. The echo responder is always the initializer: it zeroes the
// region, writes slot_bytes/slot_count into the metadata block, constructs
// both rings, then publishes with a release store to `ready`. The client
// spins on an acquire load of `ready` before touching anything else, so
// every byte the echo wrote during initialization (the metadata, and
// ShmRing's own placement-new writes to each ring's head_/tail_) is
// visible to the client once it observes ready == 1 (the usual
// release/acquire publish pattern; see ShmRing's own head_/tail_ pairing
// for the same reasoning one level down). ivshmem backs this BAR with
// ordinary host-resident memory coherent across both guests' vCPUs, so the
// same atomic ordering that makes ShmRing correct between two threads in
// one process also makes it correct between two qemu guests.
class IvshmemRegion {
public:
    static constexpr std::size_t ready_offset = 0;
    static constexpr std::size_t metadata_offset = std::hardware_destructive_interference_size;
    static constexpr std::size_t rings_offset = 2 * std::hardware_destructive_interference_size;
    static constexpr std::size_t default_slot_count = 1024;

    [[nodiscard]] static std::size_t required_bytes(std::size_t slot_bytes,
                                                     std::size_t slot_count = default_slot_count) {
        return rings_offset + (2 * ShmRing::required_bytes(slot_bytes, slot_count));
    }

    // Echo side: zeroes and lays out the region, then publishes `ready`.
    // Throws std::runtime_error if `bar` is smaller than this layout needs.
    [[nodiscard]] static IvshmemRegion initialize(std::span<std::byte> bar, std::size_t slot_bytes,
                                                   std::size_t slot_count = default_slot_count) {
        if (bar.size() < required_bytes(slot_bytes, slot_count)) {
            throw std::runtime_error(
                "ivshmem BAR2 (" + std::to_string(bar.size()) +
                " bytes) is smaller than this run's ring layout needs; size the ivshmem-plain device to at least " +
                std::to_string(required_bytes(slot_bytes, slot_count)) + " bytes");
        }
        // NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-reinterpret-cast)
        // Placement new never allocates; it constructs into memory this
        // IvshmemRegion does not own (the caller's BAR2 mapping), so there
        // is no ownership to transfer into `ready` here. The metadata
        // pointer below reads back exactly the std::uint32_t layout this
        // same function wrote (see IvshmemRegion::attach reading the same
        // offsets back after observing `ready`), so reinterpreting these
        // bytes as std::uint32_t* is the intended use, not aliasing.
        auto* ready = new (static_cast<void*>(bar.data() + ready_offset)) std::atomic<std::uint32_t>(0);
        auto* meta = reinterpret_cast<std::uint32_t*>(bar.data() + metadata_offset);
        // NOLINTEND(cppcoreguidelines-owning-memory,cppcoreguidelines-pro-type-reinterpret-cast)
        meta[0] = static_cast<std::uint32_t>(slot_bytes);
        meta[1] = static_cast<std::uint32_t>(slot_count);

        const std::size_t ring_bytes = ShmRing::required_bytes(slot_bytes, slot_count);
        ShmRing request(bar.subspan(rings_offset, ring_bytes), slot_bytes, slot_count, /*initialize=*/true);
        ShmRing response(bar.subspan(rings_offset + ring_bytes, ring_bytes), slot_bytes, slot_count,
                          /*initialize=*/true);
        // Release: every write above (metadata, both rings' head_/tail_
        // zeroing) becomes visible to a peer that acquire-loads `ready` and
        // sees 1.
        ready->store(1, std::memory_order_release);
        return {request, response};
    }

    // Client side: spins (acquire-loading `ready`) until the echo side has
    // published the layout, or `timeout` elapses, then attaches to the
    // existing rings without re-initializing them. Throws
    // std::runtime_error on timeout.
    [[nodiscard]] static IvshmemRegion attach(std::span<std::byte> bar, std::chrono::steady_clock::duration timeout) {
        // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast) - the
        // echo side's placement-new (see IvshmemRegion::initialize) already
        // created the std::atomic object at this offset; std::launder
        // recovers a typed pointer to it, which this cast is how C++
        // expresses. The metadata pointer below reads back exactly the
        // std::uint32_t layout the echo side wrote at the same offset.
        auto* ready = std::launder(reinterpret_cast<std::atomic<std::uint32_t>*>(bar.data() + ready_offset));
        // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (ready->load(std::memory_order_acquire) == 0) {
            if (std::chrono::steady_clock::now() > deadline) {
                throw std::runtime_error("timed out waiting for the ivshmem-echo responder to publish ready");
            }
            std::this_thread::yield();
        }
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) - see the comment above `ready` above.
        const auto* meta = reinterpret_cast<const std::uint32_t*>(bar.data() + metadata_offset);
        const std::size_t slot_bytes = meta[0];
        const std::size_t slot_count = meta[1];

        const std::size_t ring_bytes = ShmRing::required_bytes(slot_bytes, slot_count);
        ShmRing request(bar.subspan(rings_offset, ring_bytes), slot_bytes, slot_count, /*initialize=*/false);
        ShmRing response(bar.subspan(rings_offset + ring_bytes, ring_bytes), slot_bytes, slot_count,
                          /*initialize=*/false);
        return {request, response};
    }

    // Client pushes requests and pops responses; echo does the opposite.
    [[nodiscard]] ShmRing& request_ring() noexcept { return request_; }
    [[nodiscard]] ShmRing& response_ring() noexcept { return response_; }

private:
    IvshmemRegion(ShmRing request, ShmRing response) : request_(request), response_(response) {}

    ShmRing request_;
    ShmRing response_;
};

}  // namespace ch12
