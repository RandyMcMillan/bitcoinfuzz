// Tests for the SpecLock consensus-invariant mutator and its C++ port of the
// Lean 4 theorems in blvm-spec/lean/SpecLock/*.lean.
//
// Part 1: golden-value assertions — each @[spec_lock] theorem restated against
//         constants computed from the proved statements (cross-checked against
//         the Lean build; see SPEC_LOCK_FUZZ_PLAN.md).
// Part 2: mutator branch coverage — run the mutator over its seed space and
//         require that every arm of every invariant is exercised.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <span>
#include <vector>

#include "../invariants/spec_lock.h"
#include "../mutators/spec_lock.h"

// A recognizable edit for nonempty corpus inputs; pseudo-random bytes
// otherwise.
extern "C" size_t LLVMFuzzerMutate(uint8_t *Data, size_t Size, size_t MaxSize) {
  if (Size > 0 && MaxSize >= Size) {
    Data[0] ^= 0x80;
    return Size;
  }
  static uint64_t state = 0x9e3779b97f4a7c15ULL;
  size_t n = MaxSize < 8 ? MaxSize : 8;
  for (size_t i = 0; i < n; ++i) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    Data[i] = static_cast<uint8_t>(state);
  }
  return n;
}

static int failures = 0;

#define CHECK(cond, msg)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, msg);      \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

using namespace spec_lock;
namespace B = spec_lock::boundaries;
namespace W = spec_lock::wire;

// --- Part 1: golden values from the Lean theorems ----------------------------

static void test_check_transaction() {
  // Theorem def:GetBlockSubsidy constants sanity
  CHECK(H == 210000, "H = 210000");
  CHECK(INITIAL_SUBSIDY == 5000000000ULL, "initialSubsidy = 50e8");

  uint64_t one[] = {1};
  // PROTOCOL.md#CheckTransaction#empty-inputs
  CHECK(reject_empty_inputs(0, 1, one), "empty inputs rejected");
  // PROTOCOL.md#CheckTransaction#empty-outputs
  CHECK(reject_empty_outputs(1, 0, {}), "empty outputs rejected");
  // def:CheckTransaction boundaries
  uint64_t vmax[] = {MMAX};
  uint64_t vmax_p1[] = {MMAX + 1};
  uint64_t zero[] = {0};
  CHECK(checkTransaction(1, 1, vmax) == Verdict::valid, "v == Mmax accepted");
  CHECK(checkTransaction(1, 1, vmax_p1) == Verdict::invalid,
        "v == Mmax+1 rejected");
  CHECK(checkTransaction(1, 1, zero) == Verdict::valid, "v == 0 accepted");
  uint64_t two_max[] = {MMAX, MMAX};
  CHECK(checkTransaction(2, 2, two_max) == Verdict::valid,
        "multi-in multi-out accepted");
}

static void test_locktime() {
  CHECK(locktimeType(0), "locktime 0 is height");
  CHECK(locktimeType(499999999), "499999999 is height");
  CHECK(!locktimeType(500000000), "500000000 is timestamp");
  CHECK(!locktimeType(500000001), "500000001 is timestamp");
  for (uint64_t lt : B::LOCKTIMES)
    CHECK(locktime_type_determination(lt), "locktime determination theorem");
}

static void test_subsidy() {
  // def:GetBlockSubsidy epoch schedule, first and last epochs
  CHECK(getBlockSubsidy(0) == 5000000000ULL, "epoch 0 subsidy 50 BTC");
  CHECK(getBlockSubsidy(H) == 2500000000ULL, "epoch 1 subsidy 25 BTC");
  CHECK(getBlockSubsidy(2 * H) == 1250000000ULL, "epoch 2 subsidy 12.5 BTC");
  // Theorem:6.1.1 epoch edge (k < 32): subsidy(kH + H) = subsidy(kH) / 2
  for (uint64_t k = 0; k < 33; ++k)
    CHECK(subsidy_epoch_edge(k), "epoch edge");
  // Theorem:6.1.2: zero from epoch 33
  CHECK(getBlockSubsidy(33 * H - 1) == 1, "last 1-sat block");
  CHECK(getBlockSubsidy(33 * H) == 0, "zero at 33H");
  CHECK(getBlockSubsidy(64 * H) == 0, "zero at 64H");
  for (uint64_t h : B::HEIGHTS)
    CHECK(subsidy_zero_from_epoch_33(h), "zero past 33H");
  for (size_t i = 1; i < sizeof(B::HEIGHTS) / sizeof(B::HEIGHTS[0]); ++i)
    CHECK(subsidy_antitone(B::HEIGHTS[i - 1], B::HEIGHTS[i]),
          "subsidy antitone");
}

static void test_supply() {
  // Theorem:6.2.3
  CHECK(total_supply_exact_33h(), "totalSupply(33H) exact");
  CHECK(totalSupply(33 * H) == 2099999997690000ULL, "exact issued supply");
  CHECK(EXACT_SUPPLY_33H < MAX_MONEY, "issued < 21M cap");
  // Theorem:6.2.2
  for (uint64_t h : B::HEIGHTS)
    CHECK(total_supply_le_max(h), "supply <= max");
  // Theorem:6.2.1 + constant tail (supply_constant)
  for (uint64_t h : B::HEIGHTS) {
    CHECK(supply_constant(h), "supply constant past 33H");
    CHECK(total_supply_mono(0, h), "supply monotone");
  }
  CHECK(totalSupply(33 * H - 1) == EXACT_SUPPLY_33H,
        "supply(33H-1) == supply(33H)");
  CHECK(totalSupply(64 * H) == EXACT_SUPPLY_33H, "supply(64H) == supply(33H)");
  CHECK(totalSupply(UINT64_MAX / 4) == EXACT_SUPPLY_33H, "supply saturates");
}

static void test_clamp() {
  CHECK(clampTime(0, 100) == 25, "clamp low arm");
  CHECK(clampTime(25, 100) == 25, "clamp at low bound");
  CHECK(clampTime(400, 100) == 400, "clamp at high bound");
  CHECK(clampTime(401, 100) == 400, "clamp high arm");
  constexpr uint64_t LAST = UINT64_MAX / 4;
  CHECK(clampTime(UINT64_MAX, LAST) == 4 * LAST, "last finite upper bound");
  CHECK(clampTime(UINT64_MAX, LAST + 1) == UINT64_MAX,
        "upper bound beyond uint64 does not clip raw");
  CHECK(clampTime(1, UINT64_MAX) == LAST, "large lower bound still clips");
  CHECK(difficulty_factor_of_four(UINT64_MAX, LAST + 1),
        "factor-of-four theorem at first unrepresentable upper bound");
  for (auto [raw, expected] : B::CLAMP_PAIRS)
    CHECK(difficulty_factor_of_four(raw, expected), "factor-of-four theorem");
}

// --- Part 2: mutator branch coverage
// ------------------------------------------

// Decode a mutator output and record which theorem arms it can trigger.
struct Coverage {
  bool empty_inputs = false, nonempty_inputs = false;
  bool empty_outputs = false, nonempty_outputs = false;
  bool value_ok = false, value_over = false, value_zero = false;
  bool lt_height = false, lt_timestamp = false;
  bool subsidy_pre33 = false, subsidy_post33 = false;
  bool supply_pre33 = false, supply_post33 = false;
  bool clamp_arm = false;
};

static Coverage decode(const uint8_t *data, size_t size) {
  Coverage c;
  std::span<const uint8_t> b(data, size);
  size_t off = 0;
  uint8_t tag;
  if (!W::get_u8(b, off, tag))
    return c;
  switch (static_cast<W::Tag>(tag)) {
  case W::TX_CHECK: {
    uint8_t in_count, out_count;
    if (!W::get_u8(b, off, in_count) || !W::get_u8(b, off, out_count))
      return c;
    uint64_t vals[8];
    size_t n = out_count < 8 ? out_count : 8;
    for (size_t i = 0; i < n; ++i)
      if (!W::get_u64(b, off, vals[i]))
        return c;
    (in_count == 0 ? c.empty_inputs : c.nonempty_inputs) = true;
    (out_count == 0 ? c.empty_outputs : c.nonempty_outputs) = true;
    for (size_t i = 0; i < n; ++i) {
      if (vals[i] == 0)
        c.value_zero = true;
      else if (vals[i] <= MMAX)
        c.value_ok = true;
      else
        c.value_over = true;
    }
    break;
  }
  case W::LOCKTIME: {
    uint32_t lt;
    if (!W::get_u32(b, off, lt))
      return c;
    (locktimeType(lt) ? c.lt_height : c.lt_timestamp) = true;
    break;
  }
  case W::SUBSIDY: {
    uint64_t h;
    if (!W::get_u64(b, off, h))
      return c;
    (h < 33 * H ? c.subsidy_pre33 : c.subsidy_post33) = true;
    break;
  }
  case W::SUPPLY: {
    uint64_t h;
    if (!W::get_u64(b, off, h))
      return c;
    (h < 33 * H ? c.supply_pre33 : c.supply_post33) = true;
    break;
  }
  case W::CLAMP: {
    uint64_t raw, expected;
    if (!W::get_u64(b, off, raw) || !W::get_u64(b, off, expected))
      return c;
    c.clamp_arm = clampTime(raw, expected) != raw;
    break;
  }
  default:
    break;
  }
  return c;
}

static void test_mutator_coverage() {
  Coverage cov;
  constexpr size_t MAX_SIZE = 256;
  uint8_t buf[MAX_SIZE];
  bool decode_ok = true;
  for (unsigned seed = 0; seed < 512; ++seed) {
    size_t n = LLVMFuzzerCustomMutator(buf, 0, MAX_SIZE, seed);
    if (n < 1 || n > MAX_SIZE) {
      decode_ok = false;
      break;
    }
    Coverage c = decode(buf, n);
    cov.empty_inputs |= c.empty_inputs;
    cov.nonempty_inputs |= c.nonempty_inputs;
    cov.empty_outputs |= c.empty_outputs;
    cov.nonempty_outputs |= c.nonempty_outputs;
    cov.value_ok |= c.value_ok;
    cov.value_over |= c.value_over;
    cov.value_zero |= c.value_zero;
    cov.lt_height |= c.lt_height;
    cov.lt_timestamp |= c.lt_timestamp;
    cov.subsidy_pre33 |= c.subsidy_pre33;
    cov.subsidy_post33 |= c.subsidy_post33;
    cov.supply_pre33 |= c.supply_pre33;
    cov.supply_post33 |= c.supply_post33;
    cov.clamp_arm |= c.clamp_arm;
  }
  CHECK(decode_ok, "mutator outputs in range");
  CHECK(cov.empty_inputs && cov.nonempty_inputs,
        "inputCount 0 and nonzero seen");
  CHECK(cov.empty_outputs && cov.nonempty_outputs,
        "outputCount 0 and nonzero seen");
  CHECK(cov.value_ok, "in-range value seen");
  CHECK(cov.value_over, "Mmax+1 value seen (invalid arm)");
  CHECK(cov.value_zero, "zero value seen");
  CHECK(cov.lt_height && cov.lt_timestamp, "both locktime types seen");
  CHECK(cov.subsidy_pre33 && cov.subsidy_post33, "subsidy both sides of 33H");
  CHECK(cov.supply_pre33 && cov.supply_post33, "supply both sides of 33H");
  CHECK(cov.clamp_arm, "clamp arm triggered");
}

static void test_epoch_heights() {
  uint8_t buf[256];
  std::set<uint64_t> subsidies, supplies;
  for (unsigned seed = 0; seed < 8192; ++seed) {
    size_t n = LLVMFuzzerCustomMutator(buf, 0, sizeof(buf), seed);
    size_t off = 0;
    uint8_t tag;
    uint64_t h;
    std::span<const uint8_t> bytes(buf, n);
    if (W::get_u8(bytes, off, tag) && (tag == W::SUBSIDY || tag == W::SUPPLY) &&
        W::get_u64(bytes, off, h))
      (tag == W::SUBSIDY ? subsidies : supplies).insert(h);
  }
  for (uint64_t h : B::HEIGHTS)
    CHECK(subsidies.contains(h) && supplies.contains(h),
          "original height boundary reachable for both tags");
  auto interior = [](uint64_t h) {
    auto offset = h % H;
    return h < EPOCH_CLAMP_PAST && offset > 1 && offset < H - 1 &&
           offset != H / 2;
  };
  CHECK(std::ranges::any_of(subsidies, interior) &&
            std::ranges::any_of(supplies, interior),
        "non-boundary heights inside subsidy epochs");
  for (uint64_t k = 0; k < 64; ++k) {
    for (uint64_t i : {uint64_t{0}, H / 2, H - 1}) {
      uint64_t h = k * H + i;
      CHECK(subsidies.contains(h) && supplies.contains(h),
            "first, middle and last block reachable for both tags");
      CHECK(getBlockSubsidy(h) == (INITIAL_SUBSIDY >> k), "subsidy_in_epoch");
      uint64_t prior = h == 0 ? 0 : totalSupply(h - 1);
      CHECK(totalSupply(h) == prior + getBlockSubsidy(h),
            "supply includes this block's subsidy");
    }
  }
}

static void test_input_space() {
  // A raw mutation must edit this input, not an empty suffix after a new tag.
  constexpr std::array<uint8_t, 3> PARENT{0x9a, 0xbe, 0xef};
  std::set<uint8_t> output_counts;
  bool edited_parent = false, off_table_amount = false, small_locktime = false;
  for (size_t capacity : {5, 66, 67}) {
    std::vector<uint8_t> buf(capacity);
    for (unsigned seed = 0; seed < 2048; ++seed) {
      std::ranges::copy(PARENT, buf.begin());
      size_t n =
          LLVMFuzzerCustomMutator(buf.data(), PARENT.size(), capacity, seed);
      CHECK(n <= capacity, "mutator respected output budget");
      if (n > capacity || n == 0)
        continue;
      std::span<const uint8_t> b(buf.data(), n);
      size_t off = 1;
      if (capacity == 67 && n == 3 && b[0] == (PARENT[0] ^ 0x80) &&
          b[1] == PARENT[1] && b[2] == PARENT[2])
        edited_parent = true;
      if (capacity == 5 && n == 5 && b[0] == W::LOCKTIME) {
        uint32_t lt;
        small_locktime |= W::get_u32(b, off, lt) && lt == LOCKTIME_THRESHOLD;
      }
      if (b[0] != W::TX_CHECK || n < 3 || n < size_t{3} + 8 * b[2])
        continue;
      output_counts.insert(b[2]);
      off = 3;
      b = b.first(off + 8 * b[2]);
      uint64_t v;
      while (W::get_u64(b, off, v))
        off_table_amount |= v > 1 && v < MMAX - 1;
    }
  }
  CHECK(edited_parent, "whole corpus input reaches default mutation");
  CHECK(small_locktime, "structured locktime fits a five-byte budget");
  for (unsigned i = 0; i <= 8; ++i)
    CHECK(output_counts.contains(i),
          "complete TX_CHECK for each output count 0..8");
  CHECK(off_table_amount, "TX_CHECK includes non-boundary amounts");
  std::printf("=== SpecLock input coverage ===\n"
              "Complete transaction output counts: %zu/9; corpus edits: %s\n",
              output_counts.size(), edited_parent ? "yes" : "no");
}

int main() {
  test_check_transaction();
  test_locktime();
  test_subsidy();
  test_supply();
  test_clamp();
  test_mutator_coverage();
  test_epoch_heights();
  test_input_space();
  if (failures == 0) {
    std::printf("test_spec_lock: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "test_spec_lock: %d failure(s)\n", failures);
  return 1;
}
