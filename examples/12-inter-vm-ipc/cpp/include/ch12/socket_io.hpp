#pragma once

#include <span>

namespace ch12 {

// Reads exactly buf.size() bytes from fd, retrying on EINTR and on short
// reads. Returns false on EOF before buf is full, or on any other error;
// true once every byte has arrived.
[[nodiscard]] bool read_full(int fd, std::span<std::byte> buf) noexcept;

// Writes exactly buf.size() bytes to fd, retrying on EINTR and on short
// writes. Returns false on error; true once every byte is sent.
[[nodiscard]] bool write_full(int fd, std::span<const std::byte> buf) noexcept;

}  // namespace ch12
