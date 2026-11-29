#include "ch12/socket_io.hpp"

#include <sys/socket.h>
#include <sys/types.h>

#include <cerrno>
#include <cstddef>

namespace ch12 {

bool read_full(int fd, std::span<std::byte> buf) noexcept {
    std::size_t received = 0;
    while (received < buf.size()) {
        const ssize_t result = ::recv(fd, buf.data() + received, buf.size() - received, 0);
        if (result > 0) {
            received += static_cast<std::size_t>(result);
            continue;
        }
        if (result == 0) {
            return false;  // peer closed before sending a full record
        }
        if (errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

bool write_full(int fd, std::span<const std::byte> buf) noexcept {
    std::size_t sent = 0;
    while (sent < buf.size()) {
        const ssize_t result = ::send(fd, buf.data() + sent, buf.size() - sent, 0);
        if (result > 0) {
            sent += static_cast<std::size_t>(result);
            continue;
        }
        if (result < 0 && errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

}  // namespace ch12
