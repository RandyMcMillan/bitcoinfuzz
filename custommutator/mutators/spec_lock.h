#ifndef BITCOINFUZZ_CUSTOMMUTATOR_SPEC_LOCK_H
#define BITCOINFUZZ_CUSTOMMUTATOR_SPEC_LOCK_H

// Structured mutator for the SpecLock consensus invariants proved in
// blvm-spec/lean/SpecLock/*.lean. Mix proof boundaries, varied operands and
// mutations of the original corpus input (including its tag).
//
// Buffer layout (all integers little-endian):
//   tag 0x01 TX_CHECK : u8 inputCount, u8 outputCount, outputCount * u64 value
//   tag 0x02 LOCKTIME : u32 locktime
//   tag 0x03 SUBSIDY  : u64 height
//   tag 0x04 SUPPLY   : u64 height
//   tag 0x05 CLAMP    : u64 raw, u64 expected

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <random>

#include "../invariants/spec_lock.h"
#include <bitcoinfuzz/spec_lock_wire.h>

static constexpr size_t SPEC_LOCK_MAX_OUTPUTS = 8;
static constexpr size_t SPEC_LOCK_MAX_PAYLOAD = 3 + 8 * SPEC_LOCK_MAX_OUTPUTS;

extern "C" size_t LLVMFuzzerMutate(uint8_t *Data, size_t Size, size_t MaxSize);

extern "C" size_t LLVMFuzzerCustomMutator(uint8_t *fuzz_data, size_t size,
                                          size_t max_size, unsigned int seed) {
  if (max_size == 0)
    return 0;
  const unsigned family = seed % 6;
  if (family == 5) {
    return LLVMFuzzerMutate(fuzz_data, size, max_size);
  }

  namespace B = spec_lock::boundaries;
  namespace W = spec_lock::wire;

  uint8_t buf[SPEC_LOCK_MAX_PAYLOAD];
  uint8_t *p = buf;

  // Consume independent seed digits so every family walks its entire table.
  const bool varied = (seed / 6) % 2 != 0;
  const unsigned index = seed / 12;
  std::mt19937_64 rng(seed);
  const auto tag = static_cast<W::Tag>(family + 1);
  W::put_u8(p, tag);
  switch (tag) {
  case W::TX_CHECK: {
    W::put_u8(p, static_cast<uint8_t>(varied ? rng() : index % 3));
    uint8_t out_count =
        varied ? rng() % (SPEC_LOCK_MAX_OUTPUTS + 1) : (index / 3) % 3;
    W::put_u8(p, out_count);
    for (uint8_t i = 0; i < out_count; ++i) {
      uint64_t v =
          B::OUTPUT_VALUES[(index / 9 + i) % std::size(B::OUTPUT_VALUES)];
      if (varied)
        v = rng() % 4 == 0 ? rng() : rng() % (spec_lock::MMAX + 1);
      W::put_u64(p, v);
    }
    break;
  }
  case W::LOCKTIME: {
    W::put_u32(
        p, static_cast<uint32_t>(
               varied ? rng() : B::LOCKTIMES[index % std::size(B::LOCKTIMES)]));
    break;
  }
  case W::SUBSIDY:
  case W::SUPPLY: {
    if (varied) {
      // Uniform uint64 heights almost always land in the constant subsidy tail.
      W::put_u64(p,
                 index % 2 == 0 ? rng() % spec_lock::EPOCH_CLAMP_PAST : rng());
    } else if (index % 2 == 0) {
      W::put_u64(p, B::HEIGHTS[(index / 2) % std::size(B::HEIGHTS)]);
    } else {
      // Supply.lean: subsidy_in_epoch covers k * H + i for k < 64, i < H.
      constexpr uint64_t OFFSETS[] = {0, spec_lock::H / 2, spec_lock::H - 1};
      const unsigned epoch_case = index / 2;
      W::put_u64(p, (epoch_case % 64) * spec_lock::H +
                        OFFSETS[(epoch_case / 64) % std::size(OFFSETS)]);
    }
    break;
  }
  case W::CLAMP: {
    auto pair = B::CLAMP_PAIRS[index % std::size(B::CLAMP_PAIRS)];
    W::put_u64(p, varied ? rng() : pair.first);
    W::put_u64(p, varied ? rng() : pair.second);
    break;
  }
  default:
    return LLVMFuzzerMutate(fuzz_data, size, max_size);
  }

  size_t payload_len = static_cast<size_t>(p - buf);
  if (payload_len > max_size)
    return LLVMFuzzerMutate(fuzz_data, size, max_size);
  memcpy(fuzz_data, buf, payload_len);
  return payload_len;
}

#endif // BITCOINFUZZ_CUSTOMMUTATOR_SPEC_LOCK_H
