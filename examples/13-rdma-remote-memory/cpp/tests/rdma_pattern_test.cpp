// Tests for the RDMA verification pattern. Pure logic: no RDMA device, no VM.
// Proves the fill/verify pair the demo trusts to confirm a one-sided write
// actually detects a correct buffer and pinpoints the first corrupted byte.
#include "ch13/rdma_pattern.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace {

using ch13::fill_pattern;
using ch13::pattern_byte;
using ch13::verify_pattern;

TEST(RdmaPattern, FilledBufferVerifiesFully) {
  std::vector<std::byte> buf(4096);
  fill_pattern(buf);
  EXPECT_EQ(verify_pattern(buf), buf.size());
}

TEST(RdmaPattern, DetectsFirstCorruptedByte) {
  std::vector<std::byte> buf(4096);
  fill_pattern(buf);
  constexpr std::size_t bad_offset = 1234;
  buf[bad_offset] = static_cast<std::byte>(pattern_byte(bad_offset) ^ 0xffU);
  EXPECT_EQ(verify_pattern(buf), bad_offset);
}

TEST(RdmaPattern, AllZeroBufferFailsAtOffsetZero) {
  // A registered-but-never-written region reads as zeros; the seed makes byte 0
  // nonzero, so an untouched buffer must not verify as a match.
  std::vector<std::byte> buf(64, std::byte{0});
  EXPECT_EQ(verify_pattern(buf), 0U);
}

TEST(RdmaPattern, EmptyBufferMatches) {
  std::vector<std::byte> buf;
  EXPECT_EQ(verify_pattern(buf), 0U);
}

TEST(RdmaPattern, PatternIsDeterministic) {
  std::vector<std::byte> a(256);
  std::vector<std::byte> b(256);
  fill_pattern(a);
  fill_pattern(b);
  EXPECT_EQ(a, b);
}

}  // namespace
