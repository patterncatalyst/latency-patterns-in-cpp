#pragma once

#include <cstdint>
#include <cstring>
#include <span>

namespace ch12 {

// The wire format every transport in this chapter moves: a fixed-size
// "parcel handoff record". The first 16 bytes are the protocol header (a
// sequence number the responder echoes back unexamined, and a client-side
// steady_clock stamp the responder never reads, carried through so the
// client can compute round-trip time from the bytes it gets back rather
// than from state held across its own loop iterations). Everything after
// the header is the AuditRecord-sized payload (IPC_RECORD_BYTES), zero
// filled: its content never matters to any transport here, only its size
// does, since the point is to move IPC_RECORD_BYTES of parcel-audit-record
// weight, not to interpret it.
inline constexpr std::size_t record_header_bytes = sizeof(std::uint64_t) * 2;

struct ParcelRecord {
    std::uint64_t seq = 0;
    std::uint64_t client_stamp_ns = 0;
};

// Total on-the-wire size of one record for a given payload size.
[[nodiscard]] constexpr std::size_t wire_record_bytes(std::size_t payload_bytes) noexcept {
    return record_header_bytes + payload_bytes;
}

// Encodes `record` plus a zero-filled payload into `out`. `out.size()` must
// be >= wire_record_bytes(payload_bytes_used); bytes beyond the header and
// before the end of `out` are zeroed.
inline void encode_record(std::span<std::byte> out, const ParcelRecord& record) {
    std::memcpy(out.data(), &record.seq, sizeof(record.seq));
    std::memcpy(out.data() + sizeof(record.seq), &record.client_stamp_ns, sizeof(record.client_stamp_ns));
    if (out.size() > record_header_bytes) {
        std::memset(out.data() + record_header_bytes, 0, out.size() - record_header_bytes);
    }
}

// Decodes the 16-byte header out of `in`. `in.size()` must be >=
// record_header_bytes; the payload bytes are never interpreted.
[[nodiscard]] inline ParcelRecord decode_record(std::span<const std::byte> in) {
    ParcelRecord record;
    std::memcpy(&record.seq, in.data(), sizeof(record.seq));
    std::memcpy(&record.client_stamp_ns, in.data() + sizeof(record.seq), sizeof(record.client_stamp_ns));
    return record;
}

}  // namespace ch12
