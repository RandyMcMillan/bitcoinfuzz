#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace spec_lock::wire {

enum Tag : uint8_t {
  TX_CHECK = 0x01, // u8 inputCount, u8 outputCount, outputCount * u64 values
  LOCKTIME = 0x02, // u32 locktime
  SUBSIDY = 0x03,  // u64 height
  SUPPLY = 0x04,   // u64 height
  CLAMP = 0x05,    // u64 raw, u64 expected
};

inline void put_u8(uint8_t *&p, uint8_t v) { *p++ = v; }
inline void put_u32(uint8_t *&p, uint32_t v) {
  for (int i = 0; i < 4; ++i)
    *p++ = static_cast<uint8_t>(v >> (8 * i));
}
inline void put_u64(uint8_t *&p, uint64_t v) {
  for (int i = 0; i < 8; ++i)
    *p++ = static_cast<uint8_t>(v >> (8 * i));
}
inline bool get_u8(std::span<const uint8_t> b, size_t &off, uint8_t &v) {
  if (off + 1 > b.size())
    return false;
  v = b[off++];
  return true;
}
inline bool get_u32(std::span<const uint8_t> b, size_t &off, uint32_t &v) {
  if (off + 4 > b.size())
    return false;
  v = 0;
  for (int i = 0; i < 4; ++i)
    v |= uint32_t(b[off + i]) << (8 * i);
  off += 4;
  return true;
}
inline bool get_u64(std::span<const uint8_t> b, size_t &off, uint64_t &v) {
  if (off + 8 > b.size())
    return false;
  v = 0;
  for (int i = 0; i < 8; ++i)
    v |= uint64_t(b[off + i]) << (8 * i);
  off += 8;
  return true;
}

inline std::optional<uint64_t> subsidy_height(std::span<const uint8_t> input) {
  size_t off = 0;
  uint8_t tag;
  uint64_t height;
  if (get_u8(input, off, tag) && tag == SUBSIDY && get_u64(input, off, height))
    return height;
  return std::nullopt;
}

} // namespace spec_lock::wire
