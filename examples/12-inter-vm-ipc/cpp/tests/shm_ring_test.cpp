#include "ch12/shm_ring.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "ch12/parcel_record.hpp"

namespace ch12 {
namespace {

TEST(ShmRing, TryPopOnEmptyRingReturnsFalse) {
    constexpr std::size_t slot_bytes = wire_record_bytes(0);
    constexpr std::size_t slot_count = 4;
    std::vector<std::byte> region(ShmRing::required_bytes(slot_bytes, slot_count));
    ShmRing ring(region, slot_bytes, slot_count, /*initialize=*/true);

    std::vector<std::byte> out(slot_bytes);
    EXPECT_FALSE(ring.try_pop(out));
}

TEST(ShmRing, PushThenPopReturnsTheSameRecordInFifoOrder) {
    constexpr std::size_t slot_bytes = wire_record_bytes(0);
    constexpr std::size_t slot_count = 4;
    std::vector<std::byte> region(ShmRing::required_bytes(slot_bytes, slot_count));
    ShmRing ring(region, slot_bytes, slot_count, /*initialize=*/true);

    std::vector<std::byte> send(slot_bytes);
    std::vector<std::byte> recv(slot_bytes);

    encode_record(send, ParcelRecord{.seq = 10, .client_stamp_ns = 1});
    ASSERT_TRUE(ring.try_push(send));
    encode_record(send, ParcelRecord{.seq = 20, .client_stamp_ns = 2});
    ASSERT_TRUE(ring.try_push(send));

    ASSERT_TRUE(ring.try_pop(recv));
    EXPECT_EQ(decode_record(recv).seq, 10U);
    ASSERT_TRUE(ring.try_pop(recv));
    EXPECT_EQ(decode_record(recv).seq, 20U);
    EXPECT_FALSE(ring.try_pop(recv));
}

// A ring of slot_count N holds at most N-1 live slots: one stays empty so
// the head==tail test can tell "empty" from "full" without a separate
// counter (see ch12/shm_ring.hpp, mirroring ch05::SpscRingQueue). This
// checks that boundary exactly.
TEST(ShmRing, FullRingRejectsOneMoreThanItsUsableCapacity) {
    constexpr std::size_t slot_bytes = wire_record_bytes(0);
    constexpr std::size_t slot_count = 4;
    std::vector<std::byte> region(ShmRing::required_bytes(slot_bytes, slot_count));
    ShmRing ring(region, slot_bytes, slot_count, /*initialize=*/true);
    EXPECT_EQ(ring.capacity(), 3U);

    std::vector<std::byte> buf(slot_bytes);
    for (std::uint64_t seq = 0; seq < 3; ++seq) {
        encode_record(buf, ParcelRecord{.seq = seq, .client_stamp_ns = 0});
        ASSERT_TRUE(ring.try_push(buf));
    }
    encode_record(buf, ParcelRecord{.seq = 99, .client_stamp_ns = 0});
    EXPECT_FALSE(ring.try_push(buf));  // full

    std::vector<std::byte> out(slot_bytes);
    ASSERT_TRUE(ring.try_pop(out));
    EXPECT_EQ(decode_record(out).seq, 0U);
    EXPECT_TRUE(ring.try_push(buf));  // room again after one pop
}

TEST(ShmRing, AttachingWithoutInitializeSeesTheSameLiveCounters) {
    constexpr std::size_t slot_bytes = wire_record_bytes(0);
    constexpr std::size_t slot_count = 4;
    std::vector<std::byte> region(ShmRing::required_bytes(slot_bytes, slot_count));
    ShmRing writer(region, slot_bytes, slot_count, /*initialize=*/true);

    std::vector<std::byte> send(slot_bytes);
    encode_record(send, ParcelRecord{.seq = 7, .client_stamp_ns = 0});
    ASSERT_TRUE(writer.try_push(send));

    // A second view over the same bytes, attached rather than initialized
    // (mirrors ivshmem-client attaching to a region ivshmem-echo already
    // laid out): it must see the slot the first view just published.
    ShmRing reader(region, slot_bytes, slot_count, /*initialize=*/false);
    std::vector<std::byte> out(slot_bytes);
    ASSERT_TRUE(reader.try_pop(out));
    EXPECT_EQ(decode_record(out).seq, 7U);
}

// Correctness under real concurrency, the property that lets ipc_bench
// trust this ring across two qemu guests without a VM anywhere in this
// test (see CLAUDE.md's premise-probe rule: prove the effect before
// building a lane around it): one producer jthread, one consumer jthread
// sharing one ShmRing over a heap buffer, every sequence number arrives
// exactly once, in order, over a run long enough that a lost
// acquire/release pairing would show up as a gap or a duplicate. This is
// the TSan-sensitive test: it exercises the same ordering ShmRing uses
// across the mmap'd ivshmem BAR2 (see ch12::IvshmemRegion), just over
// ordinary heap memory instead.
TEST(ShmRing, ConcurrentProducerConsumerLosesOrDuplicatesNothing) {
    constexpr std::uint64_t item_count = 200'000;
    constexpr std::size_t slot_bytes = wire_record_bytes(8);
    constexpr std::size_t slot_count = 256;
    std::vector<std::byte> region(ShmRing::required_bytes(slot_bytes, slot_count));
    ShmRing ring(region, slot_bytes, slot_count, /*initialize=*/true);

    std::vector<std::uint64_t> received;
    received.reserve(item_count);

    std::jthread consumer([&] {
        std::vector<std::byte> out(slot_bytes);
        while (received.size() < item_count) {
            if (ring.try_pop(out)) {
                received.push_back(decode_record(out).seq);
            }
        }
    });

    std::vector<std::byte> send(slot_bytes);
    for (std::uint64_t seq = 0; seq < item_count; ++seq) {
        encode_record(send, ParcelRecord{.seq = seq, .client_stamp_ns = seq});
        while (!ring.try_push(send)) {
            // Full; the consumer thread will make room shortly.
        }
    }
    consumer.join();

    ASSERT_EQ(received.size(), item_count);
    for (std::uint64_t i = 0; i < item_count; ++i) {
        EXPECT_EQ(received[i], i) << "FIFO order broken at position " << i;
    }
}

}  // namespace
}  // namespace ch12
