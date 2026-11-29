#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "ch12/ivshmem_device.hpp"
#include "ch12/ivshmem_region.hpp"
#include "ch12/modes.hpp"
#include "ch12/parcel_record.hpp"

namespace ch12 {

int run_ivshmem_echo(const Options& options) {
    IvshmemDevice device;
    spdlog::info("ivshmem-echo: mapped {} ({} bytes)", device.sysfs_path().string(), device.bar().size());

    const std::size_t slot_bytes = wire_record_bytes(options.record_bytes);
    IvshmemRegion region = IvshmemRegion::initialize(device.bar(), slot_bytes);
    spdlog::info("ivshmem-echo: region initialized and published ready (slot_bytes={})", slot_bytes);

    std::vector<std::byte> buf(slot_bytes);
    const std::uint64_t total = options.total_round_trips();
    std::uint64_t handled = 0;
    while (handled < total) {
        if (region.request_ring().try_pop(buf)) {
            // The client only ever has one request in flight at a time
            // (see ivshmem_client.cpp's ping-pong loop), so this never
            // actually spins on a full response ring; the retry exists
            // only so a future pipelined client doesn't deadlock here
            // silently.
            while (!region.response_ring().try_push(buf)) {
            }
            ++handled;
        }
    }
    spdlog::info("ivshmem-echo: handled {} records", handled);
    return EXIT_SUCCESS;
}

}  // namespace ch12
