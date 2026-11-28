/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "../../src/SourcePropGroundGeometry.h"
#include "../../src/SourcePropGroundMath.h"
#include "mdl/SourceDisplacement.h"
#include "mdl/VmfDocument.h"

#include "vm/mat_ext.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#if defined(_MSC_VER) && defined(_M_X64)
#include <xmmintrin.h>
#endif

#include "catch2/catch_test_macros.hpp"
#include "catch2/generators/catch_generators.hpp"

namespace tb::mdl
{
namespace
{
namespace geometry = source_prop_ground_geometry;
namespace math = source_prop_ground_math;
using geometry::Point3;

#if defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__)
// TEST ONLY: keep traps masked and restore the entire CSR before Catch or callbacks.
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

struct Grid
{
  unsigned int power;
  std::vector<Point3> base;
  std::vector<Point3> points;
  std::vector<std::uint32_t> indices;

  geometry::Query query() const
  {
    return {
      power,
      base,
      points,
      indices,
      31.125,
      30.25,
      {{-1.5, -0.75, -8.0}, {1.5, 0.75, 16.0}},
      {29.625, 32.625, 29.5, 31.0},
      {{-4096.0, -4096.0, -4096.0}, {4096.0, 4096.0, 4096.0}}};
  }
};

Grid grid(const unsigned int power, const bool oriented = false)
{
  Grid result{power, {}, {}, {}};
  const auto cells = std::size_t{1} << power;
  const auto n = cells + 1;
  for (std::size_t y = 0; y < n; ++y)
  {
    for (std::size_t x = 0; x < n; ++x)
    {
      const auto u = double(x) / double(cells);
      const auto v = double(y) / double(cells);
      const auto p =
        oriented ? Point3{200.0 + 96.0 * u - 64.0 * v, 100.0 + 128.0 * u + 48.0 * v, 64.0}
                 : Point3{64.0 * u, 64.0 * v, 64.0};
      result.base.push_back(p);
      result.points.push_back({p.x, p.y, 64.125});
    }
  }
  for (std::size_t y = 0; y < cells; ++y)
  {
    for (std::size_t x = 0; x < cells; ++x)
    {
      const auto tl = std::uint32_t(y * n + x);
      const auto tr = tl + 1;
      const auto bl = tl + std::uint32_t(n);
      const auto br = bl + 1;
      const auto cell = (x + y) % 2 ? std::array{tl, bl, tr, tr, bl, br}
                                    : std::array{tl, bl, br, tl, br, tr};
      result.indices.insert(result.indices.end(), cell.begin(), cell.end());
    }
  }
  return result;
}

void moveXY(Grid& g, const std::size_t i, const double x, const double y)
{
  g.base[i].x = g.points[i].x = x;
  g.base[i].y = g.points[i].y = y;
}

geometry::Query edgeQuery(const Grid& g)
{
  auto q = g.query();
  q.chosenX = 226.0;
  q.chosenY = 191.0;
  q.localBounds.min.x = -4.0;
  q.localBounds.max.x = 4.0;
  q.localBounds.min.y = -1.0;
  q.localBounds.max.y = 1.0;
  q.deliveredFootprint = {222.0, 230.0, 190.0, 192.0};
  return q;
}

// Independent integer check against the literal Fraction oracle N/40.
// Fixture origins are in [64,128), hence exactly mantissa * 2^-46. Compare
// (origin-N/40)*5*2^46 <= excess*5*2^46 without rounded FP subtraction.
// This checks the RETURNED certificate itself, not only its policy cap.
bool certifiesFortiethOrigin(
  const double origin, const double excess, const std::uint64_t numerator)
{
  const auto originBits = std::bit_cast<std::uint64_t>(origin);
  const auto excessBits = std::bit_cast<std::uint64_t>(excess);
  constexpr auto fractionMask = std::uint64_t{0x000fffffffffffff};
  constexpr auto hidden = std::uint64_t{1} << 52;
  if ((originBits >> 52) != 1029 || (excessBits >> 63) != 0)
  {
    return false;
  }
  const auto originScaled = ((originBits & fractionMask) | hidden) * 5;
  const auto trueScaled = numerator << 43;
  if (originScaled < trueScaled)
  {
    return false;
  }
  const auto gap = originScaled - trueScaled;
  if (excessBits == 0)
  {
    return gap == 0;
  }
  const auto exponent = (excessBits >> 52) & 0x7ff;
  if (exponent == 0 || excessBits > (std::uint64_t{1003} << 52))
  {
    return false;
  }
  const auto shift = 1029 - exponent;
  const auto significand = ((excessBits & fractionMask) | hidden) * 5;
  const auto certificateFloor = shift < 64 ? significand >> shift : 0;
  return gap <= certificateFloor;
}

// A standalone public SourceDisplacement, not a Scene/Map permission fixture.
// The document stays alive in the test while the native row-backed mesh is used.
std::string nativeRows(const unsigned int power)
{
  const auto n = (std::size_t{1} << power) + 1;
  std::string text = "side { id 3 dispinfo { power " + std::to_string(power)
                     + " startposition \"[0 0 64]\"\n";
  for (const auto normals : {true, false})
  {
    text += normals ? "normals {\n" : "distances {\n";
    for (std::size_t y = 0; y < n; ++y)
    {
      text += "row" + std::to_string(y) + " \"";
      for (std::size_t x = 0; x < n; ++x)
      {
        text += normals ? "0 0 1 " : "0 ";
      }
      text += "\"\n";
    }
    text += "}\n";
  }
  return text + "} }";
}
} // namespace

TEST_CASE("SourcePropGroundGeometry actual rounded native noncardinal plateaus")
{
  const auto power = GENERATE(2u, 3u, 4u);
  const auto degrees = GENERATE(37.25, -23.5);
  const auto document = VmfDocument::parse(nativeRows(power));
  const auto world = vm::bbox3d{{-4096, -4096, -4096}, {4096, 4096, 4096}};
  auto loaded = SourceDisplacement::read(
    document,
    document.roots()[0],
    {{0, 0, 64}, {160, 0, 64}, {160, 80, 64}, {0, 80, 64}},
    {0, 0, 1},
    world);
  REQUIRE(loaded);
  REQUIRE(loaded->canEditDistances());
  // Exercise public native row authoring before the public proper Rz operation.
  const auto size = loaded->size();
  for (std::size_t row = 0; row < size; ++row)
  {
    for (std::size_t column = 0; column < size; ++column)
    {
      loaded->setDistance(row, column, 16.125);
    }
  }
  const auto rotation = vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(degrees));
  const auto native = loaded->rigidlyTransformed(rotation).translated({200, 100, 0});
  Grid g{power, {}, {}, native.indices()};
  for (const auto& p : native.basePositions())
  {
    g.base.push_back({p.x(), p.y(), p.z()});
  }
  for (const auto& p : native.positions())
  {
    g.points.push_back({p.x(), p.y(), p.z()});
  }
  REQUIRE(
    g.points.size() == ((std::size_t{1} << power) + 1) * ((std::size_t{1} << power) + 1));
  const auto center = g.points[g.points.size() / 2];
  auto q = g.query();
  q.chosenX = center.x;
  q.chosenY = center.y;
  q.localBounds.min.x = -1.0;
  q.localBounds.max.x = 1.0;
  q.localBounds.min.y = -0.5;
  q.localBounds.max.y = 0.5;
  q.deliveredFootprint = {center.x - 1.0, center.x + 1.0, center.y - 0.5, center.y + 0.5};
  for (const auto p : g.points)
  {
    CHECK(p.z == 80.125);
  }
  if (!math::compiledForAuditedPlatform())
  {
    CHECK_FALSE(geometry::contact(q));
    return;
  }
  REQUIRE(math::currentEnvironmentAdmitted());
  const auto result = geometry::contact(q);
  REQUIRE(result);
  CHECK(result->heightUpper == 80.125);
  CHECK(result->originZ == 88.125);
  CHECK(result->excessUpper == 0.0);
}

TEST_CASE("SourcePropGroundGeometry exact Fraction global edge maximum")
{
  const auto power = GENERATE(2u, 3u, 4u);
  auto g = grid(power, true);
  const auto n = (std::size_t{1} << power) + 1;
  g.points[(n / 2) * n + n / 2].z = 96.125;
  auto q = edgeQuery(g);
  const auto translated = GENERATE(false, true);
  if (translated)
  {
    for (std::size_t j = 0; j < g.points.size(); ++j)
    {
      moveXY(g, j, g.points[j].x + 0.125, g.points[j].y - 0.25);
    }
    q.chosenX += 0.125;
    q.chosenY -= 0.25;
    q.deliveredFootprint = {222.125, 230.125, 189.75, 191.75};
  }
  if (!math::compiledForAuditedPlatform())
  {
    CHECK_FALSE(geometry::contact(q));
    return;
  }
  const auto result = geometry::contact(q);
  REQUIRE(result);
  // Independent Fraction enumeration of ALL triangle vertices, original-edge /
  // box-side intersections and box-corner barycentrics, not another SH clipper.
  // For power2 the unique maximizer is (222,191,3653/40) on P->(256,208),
  // t=3/20, not a native vertex or box corner. Other powers: 3461/40,3077/40.
  // Power3 now certifies the ORIGINAL xmax=230 target: t=6/12 and y=190
  // stay exact, rather than acquiring an unnecessary later-boundary interval.
  constexpr std::array heightCeil = {
    0x1.6d4cccccccccdp+6, 0x1.5a1999999999ap+6, 0x1.33b3333333334p+6};
  constexpr std::array originCeil = {
    0x1.8d4cccccccccdp+6, 0x1.7a1999999999ap+6, 0x1.53b3333333334p+6};
  constexpr std::array budgetFloor = {
    0x1.8d4ccd0ccccccp+6, 0x1.7a1999d999999p+6, 0x1.53b3337333333p+6};
  const auto i = power - 2;
  CHECK(result->heightUpper >= heightCeil[i]);
  CHECK(result->originZ >= originCeil[i]);
  CHECK(result->originZ <= budgetFloor[i]);
  CHECK(result->originZ < 104.125); // No native/global peak fallback.
  CHECK(result->excessUpper >= 0.0);
  CHECK(result->excessUpper <= 0x1p-20);
  constexpr std::array<std::uint64_t, 3> originNumerators = {3973, 3781, 3397};
  CHECK_FALSE(certifiesFortiethOrigin(originCeil[i], 0.0, originNumerators[i]));
  CHECK(certifiesFortiethOrigin(originCeil[i], 0x1p-45, originNumerators[i]));
  CHECK(
    certifiesFortiethOrigin(result->originZ, result->excessUpper, originNumerators[i]));
  if (power == 3)
  {
    // Retain the separately enumerated nearby target as an EXTRA control, not
    // a substitute for proving the original target above. Same true maximum.
    q.localBounds.max.x = 3.0;
    q.deliveredFootprint.maxX = translated ? 229.125 : 229.0;
    const auto nearby = geometry::contact(q);
    REQUIRE(nearby);
    CHECK(nearby->heightUpper >= heightCeil[i]);
    CHECK(nearby->originZ >= originCeil[i]);
    CHECK(nearby->originZ <= budgetFloor[i]);
    CHECK(nearby->excessUpper <= 0x1p-20);
    CHECK(
      certifiesFortiethOrigin(nearby->originZ, nearby->excessUpper, originNumerators[i]));
  }
}

TEST_CASE("SourcePropGroundGeometry coverage profile and exact target refusals")
{
  if (!math::compiledForAuditedPlatform())
  {
    const auto g = grid(2);
    CHECK_FALSE(geometry::contact(g.query()));
    return;
  }
  auto g = grid(2);
  REQUIRE(geometry::contact(g.query()));
  auto q = g.query();

  // Positive exact-plateau controls precede each one-reason adversary.
  for (const auto power : {2u, 3u, 4u})
  {
    const auto other = grid(power);
    const auto result = geometry::contact(other.query());
    REQUIRE(result);
    CHECK(result->originZ == 72.125);
    CHECK(result->heightUpper == 64.125);
    CHECK(result->excessUpper == 0.0);
  }
  SECTION("missing sample")
  {
    g.points.pop_back();
    q = g.query();
  }
  SECTION("missing base")
  {
    g.base.pop_back();
    q = g.query();
  }
  SECTION("missing canonical triangle")
  {
    g.indices.resize(g.indices.size() - 3);
    q = g.query();
  }
  SECTION("duplicate canonical triangle")
  {
    std::copy_n(g.indices.begin(), 3, g.indices.begin() + 3);
  }
  SECTION("foreign index")
  {
    g.indices[0] = 999999;
  }
  SECTION("equivalent triangles wrong order")
  {
    std::swap(g.indices[0], g.indices[1]);
  }
  SECTION("wrong power")
  {
    q.power = 5;
  }
  SECTION("lateral deformation")
  {
    g.points[12].x = 32.25;
  }
  SECTION("tilted base")
  {
    g.base[12].z = 64.25;
  }
  SECTION("interior folded triangle outside the footprint still refuses")
  {
    moveXY(g, 16, 63.0, 63.0);
    // Triangle [12,16,17] has exact integer determinant +496, wrong winding.
    // EVERY changed triangle is strictly above the target, not merely its peak.
    for (std::size_t i = 0; i < g.indices.size(); i += 3)
    {
      const auto a = g.indices[i];
      const auto b = g.indices[i + 1];
      const auto c = g.indices[i + 2];
      if (a == 16 || b == 16 || c == 16)
      {
        CHECK(std::min({g.points[a].y, g.points[b].y, g.points[c].y})
              > q.deliveredFootprint.maxY);
      }
    }
  }
  SECTION("zero projected triangle")
  {
    moveXY(g, 6, g.points[5].x, g.points[5].y);
  }
  SECTION("tiny normal coordinates but underflowing determinant")
  {
    for (std::size_t i = 0; i < g.points.size(); ++i)
    {
      moveXY(g, i, g.points[i].x * 0x1p-600, g.points[i].y * 0x1p-600);
    }
    q.chosenX *= 0x1p-600;
    q.chosenY *= 0x1p-600;
    q.localBounds.min.x *= 0x1p-600;
    q.localBounds.max.x *= 0x1p-600;
    q.localBounds.min.y *= 0x1p-600;
    q.localBounds.max.y *= 0x1p-600;
    q.deliveredFootprint.minX *= 0x1p-600;
    q.deliveredFootprint.maxX *= 0x1p-600;
    q.deliveredFootprint.minY *= 0x1p-600;
    q.deliveredFootprint.maxY *= 0x1p-600;
  }
  SECTION("duplicate perimeter")
  {
    moveXY(g, 2, g.points[1].x, g.points[1].y);
  }
  SECTION("boundary backtrack")
  {
    moveXY(g, 2, 8.0, 0.0);
  }
  SECTION("boundary touch")
  {
    moveXY(g, 2, 64.0, 32.0);
  }
  SECTION("boundary crossing reaches nonadjacent segment certificate")
  {
    // The quad is unchanged; every target corner is left of all these edges.
    // Edges (0,0)->(64,8) and (0,8)->(64,0) cross at (32,4).
    // Distinct boundary vertices and the first edge's containment pass before
    // the i=0,j=3 nonadjacent disjointness certificate must refuse.
    moveXY(g, 1, 64.0, 8.0);
    moveXY(g, 2, 32.0, 80.0);
    moveXY(g, 3, 0.0, 8.0);
  }
  SECTION("actual inward perimeter cuts target although all four quad sides pass")
  {
    q.chosenX = 32.0;
    q.chosenY = 4.0;
    q.localBounds.min.x = q.localBounds.min.y = -1.0;
    q.localBounds.max.x = q.localBounds.max.y = 1.0;
    q.deliveredFootprint = {31.0, 33.0, 3.0, 5.0};
    REQUIRE(geometry::contact(q));
    // Simple shallow dent, still below the y=16 interior row; no folded cell.
    // All four original quad halfplanes contain this box. The actual adjacent
    // edges through (32,8) exclude it, despite that nominal quad containment.
    moveXY(g, 2, 32.0, 8.0);
  }
  SECTION("NaN")
  {
    g.points[0].z = std::numeric_limits<double>::quiet_NaN();
  }
  SECTION("infinity")
  {
    g.base[0].x = std::numeric_limits<double>::infinity();
  }
  SECTION("subnormal")
  {
    g.points[0].z = std::numeric_limits<double>::denorm_min();
  }
  SECTION("subnormal local bottom")
  {
    q.localBounds.min.z = std::numeric_limits<double>::denorm_min();
  }
  SECTION("overflowing determinant with admitted finite inputs")
  {
    q.worldBounds = {{-0x1p1023, -0x1p1023, -4096.0}, {0x1p1023, 0x1p1023, 4096.0}};
    REQUIRE(geometry::contact(q));
    for (std::size_t i = 0; i < g.points.size(); ++i)
    {
      moveXY(g, i, g.points[i].x * 0x1p600, g.points[i].y * 0x1p600);
    }
    q.chosenX *= 0x1p600;
    q.chosenY *= 0x1p600;
    q.localBounds.min.x *= 0x1p600;
    q.localBounds.max.x *= 0x1p600;
    q.localBounds.min.y *= 0x1p600;
    q.localBounds.max.y *= 0x1p600;
    q.deliveredFootprint.minX *= 0x1p600;
    q.deliveredFootprint.maxX *= 0x1p600;
    q.deliveredFootprint.minY *= 0x1p600;
    q.deliveredFootprint.maxY *= 0x1p600;
  }
  SECTION("outside world")
  {
    g.points[0].z = 4097.0;
  }
  SECTION("reversed local bounds")
  {
    q.localBounds.min.x = 2.0;
  }
  SECTION("zero local width")
  {
    q.localBounds.min.x = q.localBounds.max.x;
  }
  SECTION("reversed world")
  {
    q.worldBounds.min.z = 4097.0;
  }
  SECTION("body top outside world")
  {
    q.localBounds.max.z = 4096.0;
  }
  SECTION("delivered footprint differs")
  {
    q.deliveredFootprint.minX = 29.0;
  }
  SECTION("inexact translated bound no outward shell")
  {
    q.localBounds.min.x = -0x1p-54;
    q.deliveredFootprint.minX = q.chosenX;
  }
  SECTION("huge translated bound has nonzero exact sum residual")
  {
    // maxDouble+31.125 rounds to maxDouble, not infinity: exact B refuses.
    q.localBounds.max.x = std::numeric_limits<double>::max();
  }
  SECTION("translated sum genuinely overflows before delivered world checks")
  {
    q.chosenX = std::numeric_limits<double>::max();
    q.localBounds.min.x = 0.0;
    q.localBounds.max.x = std::numeric_limits<double>::max();
    q.worldBounds.min.x = -std::numeric_limits<double>::max();
    q.worldBounds.max.x = std::numeric_limits<double>::max();
    // Profile sizes/scalars/local ordering pass; exactSum(max,max) must fail.
  }
  SECTION("numerical excess budget not geometry tolerance")
  {
    q.worldBounds = {{-0x1p52, -0x1p52, -0x1p52}, {0x1p52, 0x1p52, 0x1p52}};
    REQUIRE(geometry::contact(q));
    q.localBounds.min.z = -0x1p50;
  }
  SECTION("extreme origin cancellation range")
  {
    q.localBounds.min.z = -std::numeric_limits<double>::max();
  }
  CHECK_FALSE(geometry::contact(q));
}

TEST_CASE("SourcePropGroundGeometry boundary contacts and off footprint heights")
{
  if (!math::compiledForAuditedPlatform())
  {
    return;
  }
  auto g = grid(2);
  REQUIRE(geometry::contact(g.query()));
  SECTION("exact external boundary and one binary64 step outside")
  {
    auto q = g.query();
    q.chosenX = 0.0;
    q.localBounds.min.x = 0.0;
    q.localBounds.max.x = 2.0;
    q.deliveredFootprint.minX = 0.0;
    q.deliveredFootprint.maxX = 2.0;
    REQUIRE(geometry::contact(q));
    // At x=0 the outside neighbor is subnormal and itself inadmissible.
    q.localBounds.min.x = -std::numeric_limits<double>::denorm_min();
    q.deliveredFootprint.minX = q.localBounds.min.x;
    CHECK_FALSE(geometry::contact(q));
  }
  SECTION("normal boundary one-double outside no epsilon")
  {
    for (std::size_t i = 0; i < g.points.size(); ++i)
    {
      moveXY(g, i, g.points[i].x + 128.0, g.points[i].y);
    }
    auto q = g.query();
    q.chosenX = 128.0;
    q.localBounds.min.x = 0.0;
    q.localBounds.max.x = 2.0;
    q.deliveredFootprint.minX = 128.0;
    q.deliveredFootprint.maxX = 130.0;
    REQUIRE(geometry::contact(q));
    q.chosenX = 0.0;
    q.localBounds.min.x = 0x1.fffffffffffffp+6;
    q.localBounds.max.x = 130.0;
    q.deliveredFootprint.minX = q.localBounds.min.x;
    CHECK_FALSE(geometry::contact(q));
  }
  SECTION("point line and duplicate boundary occurrences count")
  {
    g.points[12].z = 96.125;
    auto q = g.query();
    q.chosenX = q.chosenY = 24.0;
    q.localBounds.min.x = q.localBounds.min.y = -8.0;
    q.localBounds.max.x = q.localBounds.max.y = 8.0;
    q.deliveredFootprint = {16.0, 32.0, 16.0, 32.0};
    const auto result = geometry::contact(q);
    REQUIRE(result);
    CHECK(result->heightUpper == 96.125);
    CHECK(result->originZ == 104.125);
  }
  SECTION("strict AABB empty certificates exclude higher off footprint native peak")
  {
    g.points[0].z = 2048.0;
    const auto result = geometry::contact(g.query());
    REQUIRE(result);
    CHECK(result->heightUpper == 64.125);
    CHECK(result->originZ == 72.125);
  }
  SECTION("thin valid native triangle has an exact certified sign")
  {
    g = grid(2, true);
    auto q = edgeQuery(g);
    REQUIRE(geometry::contact(q));
    // epsilon=2^-45: [0,6,1] determinant is EXACTLY -8*epsilon=-2^-42.
    // Both products are exact. Fraction enumeration proves every other
    // triangle negative and full footprint area 16, all Z=64.125.
    moveXY(g, 6, 0x1.c000000000002p+7, 0x1.0800000000003p+7);
    const auto result = geometry::contact(q);
    REQUIRE(result);
    CHECK(result->heightUpper >= 64.125);
    CHECK(result->originZ >= 72.125);
    CHECK(result->originZ <= 0x1.2080004p+6);
    CHECK(result->excessUpper <= 0x1p-20);
    CHECK(certifiesFortiethOrigin(result->originZ, result->excessUpper, 2885));
  }
  SECTION("rotated base AABB contains box but quad does not")
  {
    auto oriented = grid(2, true);
    REQUIRE(geometry::contact(edgeQuery(oriented)));
    auto q = edgeQuery(oriented);
    q.chosenX = 142.0;
    q.chosenY = 102.0;
    q.deliveredFootprint = {138.0, 146.0, 101.0, 103.0};
    CHECK_FALSE(geometry::contact(q));
  }
  SECTION("center inside but one body corner outside")
  {
    auto q = g.query();
    q.localBounds.max.x = 64.0;
    q.deliveredFootprint.maxX = q.chosenX + 64.0;
    CHECK_FALSE(geometry::contact(q));
  }
}

TEST_CASE("SourcePropGroundGeometry saddle interior peak and certified membership")
{
  if (!math::compiledForAuditedPlatform())
  {
    return;
  }
  const auto power = GENERATE(2u, 3u, 4u);
  auto g = grid(power);
  REQUIRE(geometry::contact(g.query()));
  const auto cells = std::size_t{1} << power;
  const auto n = cells + 1;
  SECTION("checkerboard saddle Fraction oracle all triangles")
  {
    for (std::size_t y = 0; y < n; ++y)
    {
      for (std::size_t x = 0; x < n; ++x)
      {
        g.points[y * n + x].z += double(x % 2) - double(y % 2) * 0.5;
      }
    }
    const auto result = geometry::contact(g.query());
    REQUIRE(result);
    constexpr std::array heights = {0x1.00f8p+6, 0x1.017p+6, 0x1.026p+6};
    constexpr std::array origins = {0x1.20f8p+6, 0x1.217p+6, 0x1.226p+6};
    constexpr std::array budgets = {0x1.20f8004p+6, 0x1.2170004p+6, 0x1.2260004p+6};
    CHECK(result->heightUpper >= heights[power - 2]);
    CHECK(result->originZ >= origins[power - 2]);
    CHECK(result->originZ <= budgets[power - 2]);
    CHECK(result->excessUpper <= 0x1p-20);
  }
  SECTION("native interior peak included not corner sampled")
  {
    g.points[(n / 2) * n + n / 2].z = 96.125;
    auto q = g.query();
    q.localBounds.max.y = 2.75;
    q.deliveredFootprint.maxY = 33.0;
    const auto result = geometry::contact(q);
    REQUIRE(result);
    // All native Z<=96.125, and the exact footprint contains that native peak.
    CHECK(result->heightUpper >= 96.125);
    CHECK(result->originZ >= 104.125);
    CHECK(result->originZ <= 0x1.a080004p+6);
  }
  SECTION("exact dyadic x clip certifies the later y boundary")
  {
    // Native (0,0)->(cell,cell), x=cell/4 gives exact t=1/4,y=cell/4.
    // First-cell height is 64.125+32*min(x/cell,y/cell). Both footprints
    // have exact maximum 80.125; no inferred or snapped boundary membership.
    const auto step = 64.0 / double(cells);
    g.points[n + 1].z = 96.125;
    auto q = g.query();
    q.chosenX = step * 0.375;
    q.chosenY = step * 0.5;
    q.localBounds.min.x = -step * 0.125;
    q.localBounds.max.x = step * 0.125;
    q.localBounds.min.y = -step * 0.125;
    q.localBounds.max.y = step * 0.125;
    q.deliveredFootprint = {step * 0.25, step * 0.5, step * 0.375, step * 0.625};
    REQUIRE(geometry::contact(q));
    q.localBounds.min.y = -step * 0.25;
    q.deliveredFootprint.minY = step * 0.25;
    const auto result = geometry::contact(q);
    REQUIRE(result);
    CHECK(result->heightUpper >= 80.125);
    CHECK(result->originZ >= 88.125);
    CHECK(result->originZ <= 0x1.6080004p+6);
    CHECK(result->excessUpper <= 0x1p-20);
    CHECK(certifiesFortiethOrigin(result->originZ, result->excessUpper, 3525));
  }
  SECTION("nondyadic correlation uncertainty still refuses whole query")
  {
    // First-cell native diagonal (0,0)->(10,5), x=2 gives t=1/5,y=1.
    // The exact crossing exists, but t is not dyadic: independent interval
    // operations cannot prove the later y=1 equality. No correlation guess.
    g = grid(2);
    for (std::size_t i = 0; i < g.points.size(); ++i)
    {
      moveXY(g, i, g.points[i].x * 0.625, g.points[i].y * 0.3125);
    }
    g.points[6].z = 96.125;
    auto q = g.query();
    q.chosenX = 3.0;
    q.chosenY = 2.0;
    q.localBounds.min.x = q.localBounds.min.y = -1.0;
    q.localBounds.max.x = q.localBounds.max.y = 1.0;
    q.deliveredFootprint = {2.0, 4.0, 1.0, 3.0};
    CHECK_FALSE(geometry::contact(q));
    // A distinct safe-margin control, not a substitute for the refusal.
    // Exact Fraction maximum of BOTH targets is 3077/40, origin3397/40.
    q.localBounds.min.y = -0.75;
    q.deliveredFootprint.minY = 1.25;
    const auto control = geometry::contact(q);
    REQUIRE(control);
    CHECK(control->heightUpper >= 0x1.33b3333333334p+6);
    CHECK(control->originZ >= 0x1.53b3333333334p+6);
    CHECK(control->originZ <= 0x1.53b3337333333p+6);
    CHECK(control->excessUpper <= 0x1p-20);
    CHECK(certifiesFortiethOrigin(control->originZ, control->excessUpper, 3397));
  }
}

TEST_CASE("SourcePropGroundGeometry unsupported thread controls refuse without setters")
{
  const auto g = grid(2);
  const auto q = g.query();
  if (!math::compiledForAuditedPlatform())
  {
    CHECK_FALSE(geometry::contact(q));
    return;
  }
  REQUIRE(geometry::contact(q));
#if defined(_MSC_VER) && defined(_M_X64) && !defined(__clang__)
  for (const auto bits : {0x2000u, 0x4000u, 0x6000u, 0x8000u, 0x0040u})
  {
    bool refused = false;
    {
      const ScopedTestMxcsr mode{bits};
      refused = !geometry::contact(q).has_value();
    } // Restore BEFORE Catch, formatting or callbacks, including early unwinding.
    CHECK(refused);
    REQUIRE(geometry::contact(q));
  }
#endif
}
} // namespace tb::mdl
