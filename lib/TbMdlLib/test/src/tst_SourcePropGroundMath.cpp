/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "../../src/SourcePropGroundMath.h"

#include <bit>
#include <cstdint>
#include <limits>

#if defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__)
#include <xmmintrin.h>

#include <array>
#endif

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{
namespace math = source_prop_ground_math;
using math::Interval;

enum class Operation
{
  Add,
  Subtract,
  Multiply,
  Divide
};

std::optional<Interval> apply(Operation op, Interval a, Interval b)
{
  switch (op)
  {
  case Operation::Add:
    return math::add(a, b);
  case Operation::Subtract:
    return math::subtract(a, b);
  case Operation::Multiply:
    return math::multiply(a, b);
  case Operation::Divide:
    return math::divide(a, b);
  }
  return std::nullopt;
}

struct Oracle
{
  Operation operation;
  double a;
  double b;
  double floor;
  double ceil;
  double outerLo;
  double outerHi;
};

// Deterministic, no random seed. Generated IN MEMORY with Python stdlib:
// q = Fraction(a) op Fraction(b); r = float(q)
// floor = nextafter(r,-inf) if Fraction(r)>q else r
// ceil  = nextafter(r,+inf) if Fraction(r)<q else r
// outerLo/Hi = nextafter(floor,-inf)/nextafter(ceil,+inf).
// Inputs and all expected values are literal exact binary64, not C++ operations
// used as their own oracle. outer bounds allow at most one adjacent step beyond
// the exact floor/ceil (and therefore exclude coarse global enclosures).
constexpr Oracle Oracles[] = {
  {Operation::Add,
   0x1p+0,
   0x1p-54,
   0x1p+0,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1.0000000000002p+0},
  {Operation::Add,
   0x1p+0,
   0x1p-53,
   0x1p+0,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1.0000000000002p+0},
  {Operation::Add,
   0x1.fffffffffffffp+0,
   0x1p-52,
   0x1p+1,
   0x1p+1,
   0x1.fffffffffffffp+0,
   0x1.0000000000001p+1},
  {Operation::Add,
   0x1.8p+0,
   -0x1p-1,
   0x1p+0,
   0x1p+0,
   0x1.fffffffffffffp-1,
   0x1.0000000000001p+0},
  {Operation::Add,
   -0x1.ap+1,
   0x1.2p+0,
   -0x1.1p+1,
   -0x1.1p+1,
   -0x1.1000000000001p+1,
   -0x1.0ffffffffffffp+1},
  {Operation::Add,
   0x1p+40,
   0x1p-10,
   0x1.0000000000004p+40,
   0x1.0000000000004p+40,
   0x1.0000000000003p+40,
   0x1.0000000000005p+40},
  {Operation::Add,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1p+1,
   0x1.0000000000001p+1,
   0x1.fffffffffffffp+0,
   0x1.0000000000002p+1},
  {Operation::Add,
   0x1p-1022,
   0x1p-1022,
   0x1p-1021,
   0x1p-1021,
   0x1.fffffffffffffp-1022,
   0x1.0000000000001p-1021},
  {Operation::Subtract,
   0x1p+0,
   0x1p-54,
   0x1.fffffffffffffp-1,
   0x1p+0,
   0x1.ffffffffffffep-1,
   0x1.0000000000001p+0},
  {Operation::Subtract,
   0x1p+0,
   0x1p-53,
   0x1.fffffffffffffp-1,
   0x1.fffffffffffffp-1,
   0x1.ffffffffffffep-1,
   0x1p+0},
  {Operation::Subtract,
   0x1.fffffffffffffp+0,
   0x1p-52,
   0x1.ffffffffffffep+0,
   0x1.ffffffffffffep+0,
   0x1.ffffffffffffdp+0,
   0x1.fffffffffffffp+0},
  {Operation::Subtract,
   0x1.8p+0,
   -0x1p-1,
   0x1p+1,
   0x1p+1,
   0x1.fffffffffffffp+0,
   0x1.0000000000001p+1},
  {Operation::Subtract,
   -0x1.ap+1,
   0x1.2p+0,
   -0x1.18p+2,
   -0x1.18p+2,
   -0x1.1800000000001p+2,
   -0x1.17fffffffffffp+2},
  {Operation::Subtract,
   0x1p+40,
   0x1p-10,
   0x1.ffffffffffff8p+39,
   0x1.ffffffffffff8p+39,
   0x1.ffffffffffff7p+39,
   0x1.ffffffffffff9p+39},
  {Operation::Subtract,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1.8p-52,
   0x1.8p-52,
   0x1.7ffffffffffffp-52,
   0x1.8000000000001p-52},
  {Operation::Multiply,
   0x1.8p+0,
   0x1.4p+0,
   0x1.ep+0,
   0x1.ep+0,
   0x1.dffffffffffffp+0,
   0x1.e000000000001p+0},
  {Operation::Multiply,
   -0x1.ap+1,
   0x1.2p+0,
   -0x1.d4p+1,
   -0x1.d4p+1,
   -0x1.d400000000001p+1,
   -0x1.d3fffffffffffp+1},
  {Operation::Multiply,
   0x1p+0,
   0x1.8p+1,
   0x1.8p+1,
   0x1.8p+1,
   0x1.7ffffffffffffp+1,
   0x1.8000000000001p+1},
  {Operation::Multiply,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1p+0,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1.0000000000002p+0},
  {Operation::Multiply,
   0x1p+500,
   0x1p-400,
   0x1p+100,
   0x1p+100,
   0x1.fffffffffffffp+99,
   0x1.0000000000001p+100},
  {Operation::Multiply,
   0x1.fffffffffffffp+0,
   0x1.8p+0,
   0x1.7ffffffffffffp+1,
   0x1.8p+1,
   0x1.7fffffffffffep+1,
   0x1.8000000000001p+1},
  {Operation::Multiply,
   -0x1p+40,
   0x1.8p+1,
   -0x1.8p+41,
   -0x1.8p+41,
   -0x1.8000000000001p+41,
   -0x1.7ffffffffffffp+41},
  {Operation::Divide,
   0x1.8p+0,
   0x1.4p+0,
   0x1.3333333333333p+0,
   0x1.3333333333334p+0,
   0x1.3333333333332p+0,
   0x1.3333333333335p+0},
  {Operation::Divide,
   -0x1.ap+1,
   0x1.2p+0,
   -0x1.71c71c71c71c8p+1,
   -0x1.71c71c71c71c7p+1,
   -0x1.71c71c71c71c9p+1,
   -0x1.71c71c71c71c6p+1},
  {Operation::Divide,
   0x1p+0,
   0x1.8p+1,
   0x1.5555555555555p-2,
   0x1.5555555555556p-2,
   0x1.5555555555554p-2,
   0x1.5555555555557p-2},
  {Operation::Divide,
   0x1.0000000000001p+0,
   0x1.fffffffffffffp-1,
   0x1.0000000000001p+0,
   0x1.0000000000002p+0,
   0x1p+0,
   0x1.0000000000003p+0},
  {Operation::Divide,
   0x1p+500,
   0x1p-400,
   0x1p+900,
   0x1p+900,
   0x1.fffffffffffffp+899,
   0x1.0000000000001p+900},
  {Operation::Divide,
   0x1p-1022,
   0x1p-1,
   0x1p-1021,
   0x1p-1021,
   0x1.fffffffffffffp-1022,
   0x1.0000000000001p-1021},
  {Operation::Divide,
   0x1.fffffffffffffp+0,
   0x1.8p+0,
   0x1.5555555555554p+0,
   0x1.5555555555555p+0,
   0x1.5555555555553p+0,
   0x1.5555555555556p+0},
  {Operation::Divide,
   -0x1p+40,
   0x1.8p+1,
   -0x1.5555555555556p+38,
   -0x1.5555555555555p+38,
   -0x1.5555555555557p+38,
   -0x1.5555555555554p+38},
};

#if defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__)
// TEST ONLY: never unmask traps. No Catch assertion/formatting/callback may run
// inside this scope. Destruction restores the entire saved CSR before reporting.
class ScopedTestMxcsr
{
private:
  unsigned int m_saved;

public:
  explicit ScopedTestMxcsr(const unsigned int mode)
    : m_saved{_mm_getcsr()}
  {
    _mm_setcsr((m_saved & ~0xe07fu) | 0x1f80u | mode);
  }
  ~ScopedTestMxcsr() { _mm_setcsr(m_saved); }
  ScopedTestMxcsr(const ScopedTestMxcsr&) = delete;
  ScopedTestMxcsr& operator=(const ScopedTestMxcsr&) = delete;
};
#endif
} // namespace

TEST_CASE("SourcePropGroundMath", "[SourcePropGroundMath]")
{
  SECTION("audited compiler identity is explicit")
  {
#if defined(_MSC_VER) && _MSC_VER == 1950 && defined(_MSC_FULL_VER)                      \
  && _MSC_FULL_VER == 195035725 && defined(_MSC_BUILD) && _MSC_BUILD == 0                \
  && defined(_M_X64) && !defined(__clang__) && !defined(__INTEL_COMPILER)                \
  && !defined(__INTEL_LLVM_COMPILER)
    CHECK(math::compiledForAuditedPlatform());
#else
    CHECK_FALSE(math::compiledForAuditedPlatform());
#endif
  }

  SECTION("unsupported platforms refuse every entry")
  {
    if (!math::compiledForAuditedPlatform())
    {
      CHECK_FALSE(math::currentEnvironmentAdmitted());
      CHECK_FALSE(math::interval(0.0, 1.0));
      CHECK_FALSE(math::add({1.0, 1.0}, {2.0, 2.0}));
      CHECK_FALSE(math::subtract({1.0, 1.0}, {2.0, 2.0}));
      CHECK_FALSE(math::multiply({1.0, 1.0}, {2.0, 2.0}));
      CHECK_FALSE(math::divide({1.0, 1.0}, {2.0, 2.0}));
      CHECK_FALSE(math::reviewedTwoSum(1.0, 2.0));
      CHECK_FALSE(math::exactSum(1.0, 2.0));
      CHECK_FALSE(math::adjacentRepresentation(1.0, math::Direction::Up));
    }
  }

  if (!math::compiledForAuditedPlatform())
  {
    return;
  }
  REQUIRE(math::currentEnvironmentAdmitted());

  SECTION("validated intervals and signed zero")
  {
    CHECK(math::interval(-0.0, 0.0));
    CHECK(math::interval(-2.0, 3.0));
    CHECK_FALSE(math::interval(3.0, -2.0));
    const double invalid[] = {
      std::numeric_limits<double>::infinity(),
      -std::numeric_limits<double>::infinity(),
      std::numeric_limits<double>::quiet_NaN(),
      0x0.0000000000001p-1022,
      -0x0.fffffffffffffp-1022};
    for (const auto value : invalid)
    {
      CHECK_FALSE(math::interval(value, value));
      for (const auto op :
           {Operation::Add, Operation::Subtract, Operation::Multiply, Operation::Divide})
      {
        // Even zero shortcuts must first validate every endpoint.
        CHECK_FALSE(apply(op, {value, value}, {0.0, 0.0}));
        CHECK_FALSE(apply(op, {0.0, 0.0}, {value, value}));
        CHECK_FALSE(apply(op, {2.0, 1.0}, {1.0, 1.0}));
      }
      CHECK_FALSE(math::reviewedTwoSum(value, 0.0));
      CHECK_FALSE(math::exactSum(0.0, value));
      CHECK_FALSE(math::adjacentRepresentation(value, math::Direction::Up));
    }
  }

  SECTION("same production primitives enclose independent exact Fraction fixtures")
  {
    for (const auto& fixture : Oracles)
    {
      CAPTURE(fixture.a, fixture.b);
      const auto result =
        apply(fixture.operation, {fixture.a, fixture.a}, {fixture.b, fixture.b});
      REQUIRE(result);
      CHECK(result->lo <= fixture.floor);
      CHECK(result->hi >= fixture.ceil);
      CHECK(result->lo >= fixture.outerLo);
      CHECK(result->hi <= fixture.outerHi);
      if (
        (fixture.operation == Operation::Multiply
         || fixture.operation == Operation::Divide)
        && fixture.floor == fixture.ceil)
      {
        CHECK(result->lo == fixture.floor);
        CHECK(result->hi == fixture.ceil);
      }
    }
  }

  SECTION("integer exactness matches independent Fraction results at all signs")
  {
    struct ProductOracle
    {
      Operation operation;
      double a;
      double b;
      bool admitted;
      double lo;
      double hi;
    };
    // Literal Fraction-derived results, not rounded a*b or q*b==a as oracle.
    // Inexact rows require the old immediate-neighbor envelope. Normal hardware
    // outputs near min/max must still refuse when their REAL result is inexact.
    constexpr ProductOracle fixtures[] = {
      {Operation::Multiply, 0x1.8p+1, 0x1.4p+2, true, 0x1.ep+3, 0x1.ep+3},
      {Operation::Divide, 0x1.ep+3, 0x1.4p+2, true, 0x1.8p+1, 0x1.8p+1},
      {Operation::Divide, 0x1.8p+2, 0x1.8p+3, true, 0x1p-1, 0x1p-1},
      {Operation::Multiply,
       0x1.0000000000001p-1022,
       0x1p+1023,
       true,
       0x1.0000000000001p+1,
       0x1.0000000000001p+1},
      {Operation::Divide,
       0x1.0000000000001p+1,
       0x1p+1023,
       true,
       0x1.0000000000001p-1022,
       0x1.0000000000001p-1022},
      {Operation::Multiply,
       0x1.ffffffffffffcp+50,
       0x1.8p+1,
       true,
       0x1.7fffffffffffdp+52,
       0x1.7fffffffffffdp+52}, // 53-bit odd product
      {Operation::Multiply,
       0x1.ffffffffffffep+51,
       0x1.8p+1,
       true,
       0x1.7fffffffffffdp+53,
       0x1.7ffffffffffffp+53}, // 54-bit odd product
      {Operation::Multiply,
       0x1.fffffffffffffp+0,
       0x1.fffffffffffffp+0,
       true,
       0x1.ffffffffffffdp+1,
       0x1.fffffffffffffp+1}, // 106-bit product
      {Operation::Multiply,
       0x1.0000000000001p+0,
       0x1.fffffffffffffp-1,
       true,
       0x1.fffffffffffffp-1,
       0x1.0000000000001p+0},
      {Operation::Divide,
       0x1p+0,
       0x1.8p+1,
       true,
       0x1.5555555555554p-2,
       0x1.5555555555556p-2}, // False rounded round trip
      {Operation::Multiply, 0x1p-1021, 0x1p-1, true, 0x1p-1022, 0x1p-1022},
      {Operation::Divide, 0x1p-1021, 0x1p+1, true, 0x1p-1022, 0x1p-1022},
      {Operation::Multiply,
       0x1.fffffffffffffp+1022,
       0x1p+1,
       true,
       0x1.fffffffffffffp+1023,
       0x1.fffffffffffffp+1023},
      {Operation::Divide,
       0x1.fffffffffffffp+1022,
       0x1p-1,
       true,
       0x1.fffffffffffffp+1023,
       0x1.fffffffffffffp+1023},
      {Operation::Multiply, 0x1.fffffffffffffp-1022, 0x1p-1, false, 0.0, 0.0},
      {Operation::Multiply, 0x1.9999999999999p+1023, 0x1.4p+0, false, 0.0, 0.0}};
    const auto negative = [](const double value) {
      return std::bit_cast<double>(
        std::bit_cast<std::uint64_t>(value) ^ std::uint64_t{0x8000000000000000});
    };
    for (const auto& fixture : fixtures)
    {
      for (const auto negativeA : {false, true})
      {
        for (const auto negativeB : {false, true})
        {
          const auto a = negativeA ? negative(fixture.a) : fixture.a;
          const auto b = negativeB ? negative(fixture.b) : fixture.b;
          CAPTURE(a, b);
          const auto result = apply(fixture.operation, {a, a}, {b, b});
          if (!fixture.admitted)
          {
            CHECK_FALSE(result);
            continue;
          }
          const auto reflect = negativeA != negativeB;
          const auto lo = reflect ? negative(fixture.hi) : fixture.lo;
          const auto hi = reflect ? negative(fixture.lo) : fixture.hi;
          REQUIRE(result);
          CHECK(result->lo == lo);
          CHECK(result->hi == hi);
        }
      }
    }
  }

  SECTION("exact power of two scaling sweeps every normal exponent")
  {
    constexpr auto exponentUnit = std::uint64_t{1} << 52u;
    for (std::uint64_t exponent = 1; exponent <= 2046; ++exponent)
    {
      for (const auto fraction :
           {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{0x000fffffffffffff}})
      {
        for (const auto sign : {std::uint64_t{0}, std::uint64_t{0x8000000000000000}})
        {
          // The independent oracle changes only the encoded exponent for exact
          // scaling by two. No floating product/division computes expected data.
          const auto raw = (exponent << 52u) | fraction | sign;
          const auto value = std::bit_cast<double>(raw);
          const auto product = math::multiply({value, value}, {2.0, 2.0});
          const auto quotient = math::divide({value, value}, {2.0, 2.0});
          CAPTURE(exponent, fraction, sign);
          if (exponent < 2046)
          {
            const auto expected = std::bit_cast<double>(raw + exponentUnit);
            REQUIRE(product);
            CHECK(product->lo == expected);
            CHECK(product->hi == expected);
          }
          else
          {
            CHECK_FALSE(product); // Genuine overflow, not a bad-neighbor case.
          }
          if (exponent > 1)
          {
            const auto expected = std::bit_cast<double>(raw - exponentUnit);
            REQUIRE(quotient);
            CHECK(quotient->lo == expected);
            CHECK(quotient->hi == expected);
          }
          else
          {
            CHECK_FALSE(quotient); // Subnormal remains outside interval domain.
          }
        }
      }
    }
  }

  SECTION("genuinely inexact determinant products still have uncertain sign")
  {
    // u=2^-52: (1+u)*(1-u)-1 is EXACTLY -2^-104, not zero. The
    // rounded product equals 1, but the integer certificate must not certify it.
    const auto product = math::multiply(
      {0x1.0000000000001p+0, 0x1.0000000000001p+0},
      {0x1.ffffffffffffep-1, 0x1.ffffffffffffep-1});
    REQUIRE(product);
    CHECK(product->lo < 1.0);
    CHECK(product->hi > 1.0);
    const auto determinant = math::subtract(*product, {1.0, 1.0});
    REQUIRE(determinant);
    CHECK(determinant->lo < 0.0);
    CHECK(determinant->hi > 0.0);
  }

  SECTION("exact identities do not manufacture subnormal envelopes")
  {
    const Interval values{-2.0, 3.0};
    for (const auto result :
         {math::add(values, {-0.0, 0.0}),
          math::subtract(values, {0.0, 0.0}),
          math::multiply(values, {1.0, 1.0}),
          math::divide(values, {1.0, 1.0})})
    {
      REQUIRE(result);
      CHECK(result->lo == -2.0);
      CHECK(result->hi == 3.0);
    }
    for (const auto result :
         {math::multiply(values, {0.0, -0.0}),
          math::divide({-0.0, 0.0}, {2.0, 3.0}),
          math::subtract({2.0, 2.0}, {2.0, 2.0}),
          math::add({2.0, 2.0}, {-2.0, -2.0})})
    {
      REQUIRE(result);
      CHECK(result->lo == 0.0);
      CHECK(result->hi == 0.0);
    }
    const auto negative = math::multiply(values, {-1.0, -1.0});
    REQUIRE(negative);
    CHECK(negative->lo == -3.0);
    CHECK(negative->hi == 2.0);
    const auto independent = math::subtract(values, values);
    REQUIRE(independent);
    CHECK(independent->lo == -5.0);
    CHECK(independent->hi == 5.0);
  }

  SECTION("four corner extrema and zero denominator")
  {
    // Exact rational corner extrema: [-2,3]*[-4,5]=[-12,15],
    // [-2,3]/[2,4]=[-1,3/2], [-2,3]/[-4,-2]=[-3/2,1].
    const auto product = math::multiply({-2.0, 3.0}, {-4.0, 5.0});
    REQUIRE(product);
    CHECK(product->lo == -12.0);
    CHECK(product->hi == 15.0);
    const auto positive = math::divide({-2.0, 3.0}, {2.0, 4.0});
    REQUIRE(positive);
    CHECK(positive->lo == -1.0);
    CHECK(positive->hi == 1.5);
    const auto negative = math::divide({-2.0, 3.0}, {-4.0, -2.0});
    REQUIRE(negative);
    CHECK(negative->lo == -1.5);
    CHECK(negative->hi == 1.0);
    CHECK_FALSE(math::divide({1.0, 2.0}, {-1.0, 1.0}));
    CHECK_FALSE(math::divide({0.0, 0.0}, {-0.0, 0.0}));
    CHECK_FALSE(math::divide({0.0, 0.0}, {0.0, 1.0}));
    const auto mixed = math::multiply({0x1.8p+0, 0x1.8000000000001p+0}, {1.25, 1.25});
    REQUIRE(mixed);
    CHECK(mixed->lo == 0x1.ep+0);
    CHECK(mixed->hi == 0x1.e000000000002p+0);
    const auto independent = math::divide({2.0, 4.0}, {2.0, 4.0});
    REQUIRE(independent);
    CHECK(independent->lo == 0.5);
    CHECK(independent->hi == 2.0);
    // The failing subnormal corner is NOT an extremum; all four still matter.
    CHECK_FALSE(math::multiply({0.0, 0x1p-1022}, {0.5, 2.0}));
    CHECK_FALSE(math::divide({0.0, 0x1p-1022}, {0.5, 2.0}));
  }

  SECTION("checked six operation TwoSum and exact sum certificates")
  {
    struct SumOracle
    {
      double a;
      double b;
      double sum;
      double residual;
    };
    // Exact dyadic decompositions, including the reassociation adversary.
    const SumOracle fixtures[] = {
      {1.0, 0x1p-54, 1.0, 0x1p-54},
      {0x1p-54, 1.0, 1.0, 0x1p-54},
      {1.0, 0x1p-53, 1.0, 0x1p-53},
      {1.0, -0x1p-54, 1.0, -0x1p-54},
      {0x1.0000000000001p+0, 0x1.fffffffffffffp-1, 2.0, 0x1p-53},
      {80.125, 8.0, 88.125, 0.0},
      {88.125, -8.0, 80.125, 0.0},
      {2.0, -2.0, 0.0, 0.0},
      {-0.0, 0.0, 0.0, 0.0},
      {0x1p+500, 0x1p-400, 0x1p+500, 0x1p-400},
      {0x1p-1022, 0x1p-1022, 0x1p-1021, 0.0}};
    for (const auto& fixture : fixtures)
    {
      const auto result = math::reviewedTwoSum(fixture.a, fixture.b);
      REQUIRE(result);
      CHECK(result->sum == fixture.sum);
      CHECK(result->residual == fixture.residual);
      const auto exact = math::exactSum(fixture.a, fixture.b);
      if (fixture.residual == 0.0)
      {
        REQUIRE(exact);
        CHECK(*exact == fixture.sum);
      }
      else
      {
        CHECK_FALSE(exact);
      }
    }
  }

  SECTION("adjacent encodings at signs binades zero and normal boundaries")
  {
    struct Neighbor
    {
      double value;
      math::Direction direction;
      std::uint64_t bits;
    };
    const Neighbor fixtures[] = {
      {1.0, math::Direction::Up, 0x3ff0000000000001},
      {1.0, math::Direction::Down, 0x3fefffffffffffff},
      {-1.0, math::Direction::Up, 0xbfefffffffffffff},
      {-1.0, math::Direction::Down, 0xbff0000000000001},
      {0.0, math::Direction::Up, 0x0000000000000001},
      {-0.0, math::Direction::Down, 0x8000000000000001},
      {0x1p-1022, math::Direction::Down, 0x000fffffffffffff},
      {-0x1p-1022, math::Direction::Up, 0x800fffffffffffff},
      {0x1p-1022, math::Direction::Up, 0x0010000000000001}};
    for (const auto& fixture : fixtures)
    {
      const auto result = math::adjacentRepresentation(fixture.value, fixture.direction);
      REQUIRE(result);
      CHECK(std::bit_cast<std::uint64_t>(*result) == fixture.bits);
    }
    CHECK_FALSE(
      math::adjacentRepresentation(0x1.fffffffffffffp+1023, math::Direction::Up));
    CHECK_FALSE(
      math::adjacentRepresentation(-0x1.fffffffffffffp+1023, math::Direction::Down));
  }

  SECTION("range refusals include every corner and checked intermediate")
  {
    constexpr auto tiny = 0x1p-1022;
    constexpr auto huge = 0x1.fffffffffffffp+1023;
    CHECK_FALSE(math::multiply({tiny, tiny}, {0.5, 0.5}));         // raw subnormal
    CHECK_FALSE(math::multiply({tiny, tiny}, {0x1p-53, 0x1p-53})); // zero underflow
    CHECK_FALSE(math::divide({tiny, tiny}, {0x1p+53, 0x1p+53}));
    CHECK(math::multiply({tiny, tiny}, {2.0, 2.0}));     // normal neighbors
    CHECK_FALSE(math::divide({tiny, tiny}, {0.5, 2.0})); // one corner invalid
    CHECK_FALSE(math::multiply({tiny, tiny}, {0.5, 2.0}));
    CHECK_FALSE(math::multiply({huge, huge}, {2.0, 2.0}));
    CHECK_FALSE(math::divide({huge, huge}, {0.5, 0.5}));
    CHECK_FALSE(math::add({huge, huge}, {huge, huge}));
    CHECK_FALSE(math::subtract({-huge, -huge}, {huge, huge}));
    CHECK_FALSE(math::reviewedTwoSum(huge, huge));
    CHECK_FALSE(math::exactSum(huge, huge));
    CHECK_FALSE(math::reviewedTwoSum(0x1.0000000000001p-1022, -tiny));
    CHECK_FALSE(
      math::subtract({0x1.0000000000001p-1022, 0x1.0000000000001p-1022}, {tiny, tiny}));
    CHECK_FALSE(math::multiply({-tiny, -tiny}, {0x1p-53, 0x1p-53}));
    CHECK_FALSE(math::divide({-tiny, -tiny}, {0x1p+53, 0x1p+53}));
    // Exact min-normal/max-finite results and inexact values rounded to those
    // same hardware results are distinguished by the independent oracle table.
  }

  SECTION("read only gates refuse altered MXCSR and restore before reporting")
  {
#if defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__)
    const auto saved = _mm_getcsr();
    for (const auto mode : {0x2000u, 0x4000u, 0x6000u, 0x8000u, 0x0040u, 0x8040u})
    {
      std::array<bool, 12> refused{};
      unsigned int before = 0;
      unsigned int after = 0;
      {
        const ScopedTestMxcsr scope{mode};
        before = _mm_getcsr();
        refused = {
          !math::currentEnvironmentAdmitted(),
          !math::interval(0.0, 1.0),
          !math::add({1.0, 1.0}, {2.0, 2.0}),
          !math::subtract({1.0, 1.0}, {2.0, 2.0}),
          !math::multiply({1.0, 1.0}, {2.0, 2.0}),
          !math::divide({1.0, 1.0}, {2.0, 2.0}),
          !math::multiply({3.0, 3.0}, {5.0, 5.0}),
          !math::divide({15.0, 15.0}, {5.0, 5.0}),
          !math::reviewedTwoSum(1.0, 0x1p-54),
          !math::exactSum(0.0, 0.0),
          !math::adjacentRepresentation(1.0, math::Direction::Up),
          !math::interval(0x0.0000000000001p-1022, 0x0.0000000000001p-1022)};
        after = _mm_getcsr();
      }
      // No Catch or floating formatting occurs until the saved mode is restored.
      CHECK(_mm_getcsr() == saved);
      CHECK(after == before);
      for (const auto result : refused)
      {
        CHECK(result);
      }
    }
#endif
  }
}
} // namespace tb::mdl
