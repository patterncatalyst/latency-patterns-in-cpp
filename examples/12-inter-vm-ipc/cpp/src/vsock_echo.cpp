#include <spdlog/spdlog.h>

#include <linux/vm_sockets.h>
#include <sys/socket.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "ch12/modes.hpp"
#include "ch12/options.hpp"
#include "ch12/parcel_record.hpp"
#include "ch12/socket_io.hpp"
#include "ch12/unique_fd.hpp"

namespace ch12 {

int run_vsock_echo(const Options& options) {
    UniqueFd listener(::socket(AF_VSOCK, SOCK_STREAM, 0));
    if (!listener.valid()) {
        spdlog::error("vsock-echo: socket() failed: {}", std::strerror(errno));
        return EXIT_FAILURE;
    }

    sockaddr_vm addr{};
    addr.svm_family = static_cast<decltype(addr.svm_family)>(AF_VSOCK);
    addr.svm_port = options.port;
    addr.svm_cid = VMADDR_CID_ANY;
    if (::bind(listener.get(), reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) !=  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        0) {
        spdlog::error("vsock-echo: bind(port={}) failed: {}", options.port, std::strerror(errno));
        return EXIT_FAILURE;
    }
    if (::listen(listener.get(), /*backlog=*/1) != 0) {
        spdlog::error("vsock-echo: listen() failed: {}", std::strerror(errno));
        return EXIT_FAILURE;
    }
    spdlog::info("vsock-echo: listening on port={}", options.port);

    UniqueFd peer(::accept(listener.get(), nullptr, nullptr));
    if (!peer.valid()) {
        spdlog::error("vsock-echo: accept() failed: {}", std::strerror(errno));
        return EXIT_FAILURE;
    }
    spdlog::info("vsock-echo: accepted a connection");

    const std::size_t wire_bytes = wire_record_bytes(options.record_bytes);
    std::vector<std::byte> buf(wire_bytes);
    const std::uint64_t total = options.total_round_trips();
    std::uint64_t handled = 0;
    while (handled < total) {
        if (!read_full(peer.get(), buf)) {
            spdlog::warn("vsock-echo: peer closed after {} records (expected {})", handled, total);
            break;
        }
        if (!write_full(peer.get(), buf)) {
            spdlog::error("vsock-echo: write failed after {} records: {}", handled, std::strerror(errno));
            return EXIT_FAILURE;
        }
        ++handled;
    }
    spdlog::info("vsock-echo: handled {} records", handled);
    return EXIT_SUCCESS;
}

}  // namespace ch12
