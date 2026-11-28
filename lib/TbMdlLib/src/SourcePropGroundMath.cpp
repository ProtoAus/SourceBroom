/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "SourcePropGroundMath.h"

// CMake admits precisely the recorded toolchain; clang-cl must not masquerade.
#if defined(TB_SOURCE_GROUND_AUDITED_MSVC) && defined(_MSC_VER) && _MSC_VER == 1950      \
  && defined(_MSC_FULL_VER) && _MSC_FULL_VER == 195035725 && defined(_MSC_BUILD)         \
  && _MSC_BUILD == 0 && defined(_M_X64) && !defined(__clang__)                           \
  && !defined(__INTEL_COMPILER) && !defined(__INTEL_LLVM_COMPILER)
#define TB_SOURCE_GROUND_PLATFORM 1
#include <xmmintrin.h>

#include <bit>
#include <cfenv>
#include <cstdint>
#include <limits>
#pragma float_control(precise, on, push)
#pragma float_control(except, on)
#pragma fp_contract(off)
#else
#define TB_SOURCE_GROUND_PLATFORM 0
#endif

namespace tb::mdl::source_prop_ground_math
{
namespace
{
// Unsupported builds never instantiate binary64 representation helpers.
#if TB_SOURCE_GROUND_PLATFORM
constexpr auto Sign = std::uint64_t{0x8000000000000000};
constexpr auto Magnitude = std::uint64_t{0x7fffffffffffffff};
constexpr auto Exponent = std::uint64_t{0x7ff0000000000000};
static_assert(sizeof(double) == 8);
static_assert(std::numeric_limits<double>::is_iec559);
static_assert(std::numeric_limits<double>::radix == 2);
static_assert(std::numeric_limits<double>::digits == 53);
static_assert(std::numeric_limits<double>::min_exponent == -1021);
static_assert(std::numeric_limits<double>::max_exponent == 1024);

std::uint64_t bits(const double value) noexcept
{
  return std::bit_cast<std::uint64_t>(value);
}

bool zero(const double value) noexcept
{
  return (bits(value) & Magnitude) == 0;
}

bool admissible(const double value) noexcept
{
  const auto magnitude = bits(value) & Magnitude;
  const auto exponent = magnitude & Exponent;
  return magnitude == 0 || (exponent != 0 && exponent != Exponent);
}

double negate(const double value) noexcept
{
  return std::bit_cast<double>(bits(value) ^ Sign);
}

bool valid(const Interval value) noexcept
{
  return admissible(value.lo) && admissible(value.hi) && value.lo <= value.hi;
}

// For positive finite IEEE encodings, integer order is real order; negative
// encodings reverse that order. Zero's neighbor is the signed min subnormal,
// never min normal. No arithmetic or CRT nextafter participates in the step.
std::optional<double> adjacent(const double value, const Direction direction) noexcept
{
  if (!admissible(value))
  {
    return std::nullopt;
  }
  auto representation = bits(value);
  if (zero(value))
  {
    representation = direction == Direction::Up ? 1 : Sign | 1;
  }
  else if (((representation & Sign) == 0) == (direction == Direction::Up))
  {
    ++representation;
  }
  else
  {
    --representation;
  }
  if ((representation & Exponent) == Exponent)
  {
    return std::nullopt;
  }
  return std::bit_cast<double>(representation);
}

// For admitted finite inputs, an addition can be real zero only for opposites;
// a subtraction can be real zero only for equals. Checking that identity before
// accepting raw zero rules out underflow mistaken for an exact residual.
bool checkedAdd(const double a, const double b, const double result) noexcept
{
  return admissible(result) && (!zero(result) || a == negate(b));
}

bool checkedSubtract(const double a, const double b, const double result) noexcept
{
  return admissible(result) && (!zero(result) || a == b);
}

std::optional<TwoSum> twoSum(const double a, const double b) noexcept
{
  if (!admissible(a) || !admissible(b))
  {
    return std::nullopt;
  }
  // Knuth's six-operation error-free transform under strict nearest binary64.
  // Each result must be normal or identity-proved zero. No overflowing or
  // underflowing intermediate is allowed to certify exactness. Under these
  // conditions s + e equals the exact real a + b, not a rounded round trip.
  const double s = a + b;
  if (!checkedAdd(a, b, s))
  {
    return std::nullopt;
  }
  const double bb = s - a;
  if (!checkedSubtract(s, a, bb))
  {
    return std::nullopt;
  }
  const double aa = s - bb;
  if (!checkedSubtract(s, bb, aa))
  {
    return std::nullopt;
  }
  const double br = b - bb;
  if (!checkedSubtract(b, bb, br))
  {
    return std::nullopt;
  }
  const double ar = a - aa;
  if (!checkedSubtract(a, aa, ar))
  {
    return std::nullopt;
  }
  const double e = ar + br;
  if (!checkedAdd(ar, br, e))
  {
    return std::nullopt;
  }
  return TwoSum{s, e};
}

std::optional<Interval> widened(const double value) noexcept
{
  if (!admissible(value) || zero(value))
  {
    return std::nullopt;
  }
  const auto lo = adjacent(value, Direction::Down);
  const auto hi = adjacent(value, Direction::Up);
  if (!lo || !hi || !admissible(*lo) || !admissible(*hi))
  {
    return std::nullopt;
  }
  // One independently rounded operation lies between the immediate neighbors
  // of its RN result. Boundary neighbors are checked, not clamped or skipped.
  return Interval{*lo, *hi};
}

std::optional<Interval> scalarAdd(const double a, const double b) noexcept
{
  const auto result = twoSum(a, b);
  if (!result)
  {
    return std::nullopt;
  }
  if (zero(result->residual))
  {
    return Interval{result->sum, result->sum};
  }
  return widened(result->sum);
}

struct OddDyadic
{
  std::uint64_t significand;
  int exponent;
  bool negative;
};

std::optional<OddDyadic> normalDyadic(const double value) noexcept
{
  const auto representation = bits(value);
  const auto rawExponent = representation & Exponent;
  if (rawExponent == 0 || rawExponent == Exponent)
  {
    return std::nullopt; // Zero, subnormal and nonfinite are not normal triples.
  }
  const auto significand =
    (representation & std::uint64_t{0x000fffffffffffff}) | (std::uint64_t{1} << 52u);
  const auto trailing = std::countr_zero(significand); // Nonzero, count in [0,52].
  return OddDyadic{
    significand >> trailing,
    static_cast<int>(rawExponent >> 52u) - 1075 + trailing,
    (representation & Sign) != 0};
}

bool exactProduct(const double a, const double b, const double target) noexcept
{
  const auto x = normalDyadic(a);
  const auto y = normalDyadic(b);
  const auto z = normalDyadic(target);
  if (!x || !y || !z)
  {
    return false;
  }
  // Each value is sign * odd significand * 2^exponent, uniquely. Odd products
  // need no further normalization. Target divisibility proves the full real
  // product without forming a possibly 106-bit integer or rounding a product.
  // Exponents are in [-1074,1023], so their sum fits signed int.
  return (x->negative != y->negative) == z->negative
         && x->exponent + y->exponent == z->exponent
         && z->significand % y->significand == 0
         && z->significand / y->significand == x->significand;
}

std::optional<Interval> scalarMultiply(const double a, const double b) noexcept
{
  if (zero(a) || zero(b))
  {
    return Interval{0.0, 0.0};
  }
  if (a == 1.0 || b == 1.0)
  {
    const auto value = a == 1.0 ? b : a;
    return Interval{value, value};
  }
  if (a == -1.0 || b == -1.0)
  {
    const auto value = negate(a == -1.0 ? b : a);
    return Interval{value, value};
  }
  const double value = a * b;
  if (exactProduct(a, b, value))
  {
    return Interval{value, value};
  }
  // Nonzero factors cannot have exact-zero product.
  return widened(value);
}

std::optional<Interval> scalarDivide(const double a, const double b) noexcept
{
  if (zero(a))
  {
    return Interval{0.0, 0.0};
  }
  if (b == 1.0 || b == -1.0)
  {
    const auto value = b == 1.0 ? a : negate(a);
    return Interval{value, value};
  }
  const double value = a / b;
  // Certify the exact real identity value*b=a, NOT rounded value*b==a:
  // RN(1/3)*3 rounds to 1 but its exact dyadic product is 1-2^-54.
  if (exactProduct(value, b, a))
  {
    return Interval{value, value};
  }
  // The caller has excluded zero denominator; nonzero numerator cannot yield
  // real zero. widened refuses raw zero, subnormal, infinity and bad neighbors.
  return widened(value);
}

enum class Operation
{
  Add,
  Subtract,
  Multiply,
  Divide
};

std::optional<Interval> calculate(
  const Interval a, const Interval b, const Operation operation) noexcept
{
  if (!valid(a) || !valid(b))
  {
    return std::nullopt;
  }
  if (operation == Operation::Add || operation == Operation::Subtract)
  {
    const auto lo =
      operation == Operation::Add ? scalarAdd(a.lo, b.lo) : scalarAdd(a.lo, negate(b.hi));
    const auto hi =
      operation == Operation::Add ? scalarAdd(a.hi, b.hi) : scalarAdd(a.hi, negate(b.lo));
    if (!lo || !hi)
    {
      return std::nullopt;
    }
    return Interval{lo->lo, hi->hi};
  }
  if (operation == Operation::Divide && b.lo <= 0.0 && b.hi >= 0.0)
  {
    return std::nullopt;
  }
  const double av[] = {a.lo, a.hi};
  const double bv[] = {b.lo, b.hi};
  Interval corners[4];
  unsigned int index = 0;
  // All four corners must succeed BEFORE their extrema are used. A failing
  // corner refuses the entire operation, even if another corner would win.
  for (const auto x : av)
  {
    for (const auto y : bv)
    {
      const auto corner =
        operation == Operation::Multiply ? scalarMultiply(x, y) : scalarDivide(x, y);
      if (!corner)
      {
        return std::nullopt;
      }
      corners[index++] = *corner;
    }
  }
  auto result = corners[0];
  for (const auto corner : corners)
  {
    if (corner.lo < result.lo)
    {
      result.lo = corner.lo;
    }
    if (corner.hi > result.hi)
    {
      result.hi = corner.hi;
    }
  }
  return result;
}

// Every exported numerical entry gates before calling any arithmetic helper.
std::optional<Interval> evaluate(
  const Interval a, const Interval b, const Operation operation) noexcept
{
  if (!currentEnvironmentAdmitted())
  {
    return std::nullopt;
  }
  const auto result = calculate(a, b, operation);
  return currentEnvironmentAdmitted() ? result : std::nullopt;
}
#endif
} // namespace

bool compiledForAuditedPlatform() noexcept
{
  return TB_SOURCE_GROUND_PLATFORM != 0;
}

bool currentEnvironmentAdmitted() noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  // Read-only MXCSR: all six traps masked, nearest RC, FTZ and DAZ clear.
  // Sticky status bits 0..5 are intentionally irrelevant. SSE2 binary64 only;
  // no x87/long double operation is part of this foundation.
  const auto controls = _mm_getcsr();
  return (controls & 0xffc0u) == 0x1f80u && std::fegetround() == FE_TONEAREST;
#else
  return false;
#endif
}

std::optional<Interval> interval(const double lo, const double hi) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  if (!currentEnvironmentAdmitted())
  {
    return std::nullopt;
  }
  const auto result =
    valid({lo, hi}) ? std::optional<Interval>{Interval{lo, hi}} : std::nullopt;
  return currentEnvironmentAdmitted() ? result : std::nullopt;
#else
  (void)lo;
  (void)hi;
  return std::nullopt;
#endif
}

std::optional<Interval> add(const Interval a, const Interval b) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  return evaluate(a, b, Operation::Add);
#else
  (void)a;
  (void)b;
  return std::nullopt;
#endif
}

std::optional<Interval> subtract(const Interval a, const Interval b) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  return evaluate(a, b, Operation::Subtract);
#else
  (void)a;
  (void)b;
  return std::nullopt;
#endif
}

std::optional<Interval> multiply(const Interval a, const Interval b) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  return evaluate(a, b, Operation::Multiply);
#else
  (void)a;
  (void)b;
  return std::nullopt;
#endif
}

std::optional<Interval> divide(const Interval a, const Interval b) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  return evaluate(a, b, Operation::Divide);
#else
  (void)a;
  (void)b;
  return std::nullopt;
#endif
}

std::optional<TwoSum> reviewedTwoSum(const double a, const double b) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  if (!currentEnvironmentAdmitted())
  {
    return std::nullopt;
  }
  const auto result = twoSum(a, b);
  return currentEnvironmentAdmitted() ? result : std::nullopt;
#else
  (void)a;
  (void)b;
  return std::nullopt;
#endif
}

std::optional<double> exactSum(const double a, const double b) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  if (!currentEnvironmentAdmitted())
  {
    return std::nullopt;
  }
  const auto result = twoSum(a, b);
  const auto exact =
    result && zero(result->residual) ? std::optional<double>{result->sum} : std::nullopt;
  return currentEnvironmentAdmitted() ? exact : std::nullopt;
#else
  (void)a;
  (void)b;
  return std::nullopt;
#endif
}

std::optional<double> adjacentRepresentation(
  const double value, const Direction direction) noexcept
{
#if TB_SOURCE_GROUND_PLATFORM
  if (!currentEnvironmentAdmitted())
  {
    return std::nullopt;
  }
  const auto result = adjacent(value, direction);
  return currentEnvironmentAdmitted() ? result : std::nullopt;
#else
  (void)value;
  (void)direction;
  return std::nullopt;
#endif
}
} // namespace tb::mdl::source_prop_ground_math

#if TB_SOURCE_GROUND_PLATFORM
#pragma float_control(pop)
#endif
