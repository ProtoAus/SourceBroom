/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "SourcePropGroundGeometry.h"

#if defined(TB_SOURCE_GROUND_AUDITED_MSVC) && defined(_MSC_VER) && _MSC_VER == 1950      \
  && defined(_MSC_FULL_VER) && _MSC_FULL_VER == 195035725 && defined(_MSC_BUILD)         \
  && _MSC_BUILD == 0 && defined(_M_X64) && !defined(__clang__)                           \
  && !defined(__INTEL_COMPILER) && !defined(__INTEL_LLVM_COMPILER)
#define TB_SOURCE_GROUND_GEOMETRY_PLATFORM 1
#include "SourcePropGroundMath.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#pragma float_control(precise, on, push)
#pragma float_control(except, on)
#pragma fp_contract(off)
#else
#define TB_SOURCE_GROUND_GEOMETRY_PLATFORM 0
#endif

namespace tb::mdl::source_prop_ground_geometry
{
namespace
{
#if TB_SOURCE_GROUND_GEOMETRY_PLATFORM
namespace math = source_prop_ground_math;
using I = std::optional<math::Interval>;

I scalar(const double x) noexcept
{
  return math::interval(x, x);
}
I add(const I a, const I b) noexcept
{
  return a && b ? math::add(*a, *b) : std::nullopt;
}
I sub(const I a, const I b) noexcept
{
  return a && b ? math::subtract(*a, *b) : std::nullopt;
}
I mul(const I a, const I b) noexcept
{
  return a && b ? math::multiply(*a, *b) : std::nullopt;
}
I div(const I a, const I b) noexcept
{
  return a && b ? math::divide(*a, *b) : std::nullopt;
}

double negative(const double x) noexcept
{
  return std::bit_cast<double>(std::bit_cast<std::uint64_t>(x) ^ 0x8000000000000000ull);
}

I orient(const Point3 a, const Point3 b, const Point3 c) noexcept
{
  return sub(
    mul(sub(scalar(b.x), scalar(a.x)), sub(scalar(c.y), scalar(a.y))),
    mul(sub(scalar(b.y), scalar(a.y)), sub(scalar(c.x), scalar(a.x))));
}

bool positive(const I a) noexcept
{
  return a && a->lo > 0.0;
}
bool nonnegative(const I a) noexcept
{
  return a && a->lo >= 0.0;
}
bool sameSide(const I a, const I b) noexcept
{
  return a && b && ((a->lo > 0.0 && b->lo > 0.0) || (a->hi < 0.0 && b->hi < 0.0));
}
bool sameXY(const Point3 a, const Point3 b) noexcept
{
  return a.x == b.x && a.y == b.y;
}
bool validPoint(const Point3 p) noexcept
{
  return scalar(p.x) && scalar(p.y) && scalar(p.z);
}
bool validBox(const BoxData b) noexcept
{
  return validPoint(b.min) && validPoint(b.max) && b.min.x <= b.max.x
         && b.min.y <= b.max.y && b.min.z <= b.max.z;
}
bool contains(const BoxData b, const Point3 p) noexcept
{
  return b.min.x <= p.x && p.x <= b.max.x && b.min.y <= p.y && p.y <= b.max.y
         && b.min.z <= p.z && p.z <= b.max.z;
}

double minimum(const double a, const double b) noexcept
{
  return a < b ? a : b;
}
double maximum(const double a, const double b) noexcept
{
  return a > b ? a : b;
}

bool disjoint(const Point3 a, const Point3 b, const Point3 c, const Point3 d) noexcept
{
  // Raw admitted binary64 comparisons give exact strict bounding-box separation.
  if (
    maximum(a.x, b.x) < minimum(c.x, d.x) || maximum(c.x, d.x) < minimum(a.x, b.x)
    || maximum(a.y, b.y) < minimum(c.y, d.y) || maximum(c.y, d.y) < minimum(a.y, b.y))
  {
    return true;
  }
  return sameSide(orient(a, b, c), orient(a, b, d))
         || sameSide(orient(c, d, a), orient(c, d, b));
}

bool forward(const Point3 a, const Point3 b, const Point3 c) noexcept
{
  return positive(add(
    mul(sub(scalar(b.x), scalar(a.x)), sub(scalar(c.x), scalar(b.x))),
    mul(sub(scalar(b.y), scalar(a.y)), sub(scalar(c.y), scalar(b.y)))));
}

bool insideEdge(const Point3 a, const Point3 b, const Footprint f) noexcept
{
  for (const auto x : {f.minX, f.maxX})
  {
    for (const auto y : {f.minY, f.maxY})
    {
      if (!nonnegative(orient(a, b, {x, y, 0.0})))
      {
        return false;
      }
    }
  }
  return true;
}

struct Vertex
{
  math::Interval x;
  math::Interval y;
  math::Interval z;
};

struct Polygon
{
  std::array<Vertex, 48> vertices;
  std::size_t size = 0;

  bool append(const Vertex v) noexcept
  {
    if (size == vertices.size())
    {
      return false;
    }
    vertices[size++] = v;
    return true;
  }
};

math::Interval axis(const Vertex v, const bool useX) noexcept
{
  return useX ? v.x : v.y;
}

// -1 outside, +1 inside, 0 uncertain. Exact singleton boundary is inside.
int classify(const math::Interval a, const double plane, const bool lower) noexcept
{
  if (lower)
  {
    return a.lo >= plane ? 1 : a.hi < plane ? -1 : 0;
  }
  return a.hi <= plane ? 1 : a.lo > plane ? -1 : 0;
}

bool boundary(const math::Interval a, const double plane) noexcept
{
  return a.lo == plane && a.hi == plane;
}

std::optional<Vertex> crossing(
  const Vertex a,
  const Vertex b,
  const bool useX,
  const double plane,
  const std::optional<double> constantZ) noexcept
{
  const auto aa = axis(a, useX);
  const auto bb = axis(b, useX);
  if (boundary(aa, plane))
  {
    return a;
  }
  if (boundary(bb, plane))
  {
    return b;
  }
  const auto t = div(sub(scalar(plane), aa), sub(bb, aa));
  // Neither endpoint is the boundary: the true crossing is strictly interior.
  if (!t || t->lo <= 0.0 || t->hi >= 1.0)
  {
    return std::nullopt;
  }
  const auto x = useX ? scalar(plane) : add(a.x, mul(t, sub(b.x, a.x)));
  const auto y = useX ? add(a.y, mul(t, sub(b.y, a.y))) : scalar(plane);
  const auto z = constantZ ? scalar(*constantZ) : add(a.z, mul(t, sub(b.z, a.z)));
  if (!x || !y || !z)
  {
    return std::nullopt;
  }
  // Each occurrence witnesses a real exact clipped point. Only the current
  // constrained axis becomes singleton; other component dependency stays enclosed.
  return Vertex{*x, *y, *z};
}

bool clip(
  const Polygon& input,
  Polygon& output,
  const bool useX,
  const double plane,
  const bool lower,
  const std::optional<double> constantZ) noexcept
{
  output.size = 0;
  std::array<int, 48> sides{};
  for (std::size_t i = 0; i < input.size; ++i)
  {
    sides[i] = classify(axis(input.vertices[i], useX), plane, lower);
    if (sides[i] == 0)
    {
      return false;
    }
  }
  for (std::size_t i = 0; i < input.size; ++i)
  {
    const auto previous = i == 0 ? input.size - 1 : i - 1;
    if (sides[previous] != sides[i])
    {
      const auto v =
        crossing(input.vertices[previous], input.vertices[i], useX, plane, constantZ);
      if (!v || !output.append(*v))
      {
        return false;
      }
    }
    if (sides[i] > 0 && !output.append(input.vertices[i]))
    {
      return false;
    }
  }
  return true;
}

std::optional<Contact> solve(const Query& q) noexcept
{
  if (q.power < 2 || q.power > 4)
  {
    return std::nullopt;
  }
  const auto cells = std::size_t{1} << q.power;
  const auto n = cells + 1;
  if (
    q.basePositions.size() != n * n || q.positions.size() != n * n
    || q.indices.size() != cells * cells * 6 || !validBox(q.localBounds)
    || !validBox(q.worldBounds) || !scalar(q.chosenX) || !scalar(q.chosenY)
    || q.localBounds.min.x >= q.localBounds.max.x
    || q.localBounds.min.y >= q.localBounds.max.y)
  {
    return std::nullopt;
  }
  const auto minX = math::exactSum(q.chosenX, q.localBounds.min.x);
  const auto maxX = math::exactSum(q.chosenX, q.localBounds.max.x);
  const auto minY = math::exactSum(q.chosenY, q.localBounds.min.y);
  const auto maxY = math::exactSum(q.chosenY, q.localBounds.max.y);
  const auto f = q.deliveredFootprint;
  if (
    !minX || !maxX || !minY || !maxY || !scalar(f.minX) || !scalar(f.maxX)
    || !scalar(f.minY) || !scalar(f.maxY) || *minX != f.minX || *maxX != f.maxX
    || *minY != f.minY || *maxY != f.maxY || f.minX >= f.maxX || f.minY >= f.maxY
    || f.minX < q.worldBounds.min.x || f.maxX > q.worldBounds.max.x
    || f.minY < q.worldBounds.min.y || f.maxY > q.worldBounds.max.y
    || q.chosenX < q.worldBounds.min.x || q.chosenX > q.worldBounds.max.x
    || q.chosenY < q.worldBounds.min.y || q.chosenY > q.worldBounds.max.y)
  {
    return std::nullopt;
  }
  bool plateau = true;
  const auto height = q.positions[0].z;
  const auto baseZ = q.basePositions[0].z;
  for (std::size_t i = 0; i < n * n; ++i)
  {
    const auto b = q.basePositions[i];
    const auto p = q.positions[i];
    if (
      !validPoint(b) || !validPoint(p) || !contains(q.worldBounds, b)
      || !contains(q.worldBounds, p) || b.z != baseZ || !sameXY(b, p))
    {
      return std::nullopt;
    }
    plateau = plateau && p.z == height;
  }
  // EXACT rebuild() checkerboard order, not merely an equivalent triangle set.
  std::size_t index = 0;
  for (std::size_t y = 0; y < cells; ++y)
  {
    for (std::size_t x = 0; x < cells; ++x)
    {
      const auto tl = static_cast<std::uint32_t>(y * n + x);
      const auto tr = tl + 1;
      const auto bl = tl + static_cast<std::uint32_t>(n);
      const auto br = bl + 1;
      const auto expected = (x + y) % 2 ? std::array{tl, bl, tr, tr, bl, br}
                                        : std::array{tl, bl, br, tl, br, tr};
      for (const auto e : expected)
      {
        if (q.indices[index++] != e)
        {
          return std::nullopt;
        }
      }
    }
  }
  std::array<Point3, 64> ring{};
  std::size_t count = 0;
  for (std::size_t x = 0; x < cells; ++x)
  {
    ring[count++] = q.positions[x];
  }
  for (std::size_t y = 0; y < cells; ++y)
  {
    ring[count++] = q.positions[y * n + cells];
  }
  for (std::size_t x = cells; x > 0; --x)
  {
    ring[count++] = q.positions[cells * n + x];
  }
  for (std::size_t y = cells; y > 0; --y)
  {
    ring[count++] = q.positions[y * n];
  }
  const std::array quad = {ring[0], ring[cells], ring[2 * cells], ring[3 * cells]};
  for (std::size_t i = 0; i < 4; ++i)
  {
    if (
      !positive(orient(quad[i], quad[(i + 1) % 4], quad[(i + 2) % 4]))
      || !insideEdge(quad[i], quad[(i + 1) % 4], f))
    {
      return std::nullopt;
    }
  }
  for (std::size_t i = 0; i < count; ++i)
  {
    const auto next = (i + 1) % count;
    const auto after = (i + 2) % count;
    const auto turn = orient(ring[i], ring[next], ring[after]);
    if (
      !turn
      || (!(turn->lo > 0.0 || turn->hi < 0.0) && !forward(ring[i], ring[next], ring[after]))
      || !insideEdge(ring[i], ring[next], f))
    {
      return std::nullopt;
    }
    for (std::size_t j = i + 1; j < count; ++j)
    {
      if (sameXY(ring[i], ring[j]))
      {
        return std::nullopt;
      }
      if (
        j != next && (j + 1) % count != i
        && !disjoint(ring[i], ring[next], ring[j], ring[(j + 1) % count]))
      {
        return std::nullopt;
      }
    }
  }
  // Canonical disk + simple boundary + all strict consistent triangle signs
  // imply degree one inside, zero outside: an embedded closed PL disk. The
  // rectangle lies in every inward boundary halfplane, hence in its kernel.
  // Check ALL triangles before any plateau/empty-footprint shortcut.
  for (std::size_t i = 0; i < q.indices.size(); i += 3)
  {
    const auto area = orient(
      q.positions[q.indices[i]],
      q.positions[q.indices[i + 1]],
      q.positions[q.indices[i + 2]]);
    if (!area || area->hi >= 0.0)
    {
      return std::nullopt;
    }
  }
  double upper = height;
  double width = 0.0;
  bool found = plateau;
  if (!plateau)
  {
    for (std::size_t i = 0; i < q.indices.size(); i += 3)
    {
      Polygon a, b;
      const auto p = q.positions[q.indices[i]];
      const auto r = q.positions[q.indices[i + 1]];
      const auto s = q.positions[q.indices[i + 2]];
      if (
        maximum(maximum(p.x, r.x), s.x) < f.minX
        || minimum(minimum(p.x, r.x), s.x) > f.maxX
        || maximum(maximum(p.y, r.y), s.y) < f.minY
        || minimum(minimum(p.y, r.y), s.y) > f.maxY)
      {
        continue; // Certified empty, STRICT separation; equality is a contact.
      }
      for (const auto v : {p, r, s})
      {
        if (!a.append({{v.x, v.x}, {v.y, v.y}, {v.z, v.z}}))
        {
          return std::nullopt;
        }
      }
      const auto constant =
        p.z == r.z && p.z == s.z ? std::optional<double>{p.z} : std::nullopt;
      // Occurrence bounds 3->6->12->24->48; <=45 edges, <=90 append attempts.
      if (
        !clip(a, b, true, f.minX, true, constant)
        || !clip(b, a, true, f.maxX, false, constant)
        || !clip(a, b, false, f.minY, true, constant)
        || !clip(b, a, false, f.maxY, false, constant))
      {
        return std::nullopt;
      }
      for (std::size_t j = 0; j < a.size; ++j)
      {
        const auto z = a.vertices[j].z;
        const auto w = sub(z, scalar(z.lo));
        if (!w)
        {
          return std::nullopt;
        }
        width = maximum(width, w->hi);
        upper = found ? maximum(upper, z.hi) : z.hi;
        found = true;
      }
    }
  }
  if (!found)
  {
    return std::nullopt;
  }
  // Each U witnesses a true clipped point with L<=z<=U. For H=max U and
  // M=true maximum on this SAME exact rectangle, 0<=H-M<=max up(U-L).
  const auto difference = math::reviewedTwoSum(upper, negative(q.localBounds.min.z));
  if (!difference)
  {
    return std::nullopt;
  }
  auto origin = std::optional<double>{difference->sum};
  if (difference->residual > 0.0)
  {
    origin = math::adjacentRepresentation(*origin, math::Direction::Up);
  }
  if (
    !origin || !scalar(*origin) || *origin < q.worldBounds.min.z
    || *origin > q.worldBounds.max.z)
  {
    return std::nullopt;
  }
  const auto bottom = math::reviewedTwoSum(*origin, q.localBounds.min.z);
  if (!bottom)
  {
    return std::nullopt;
  }
  auto floor = std::optional<double>{bottom->sum};
  if (bottom->residual < 0.0)
  {
    floor = math::adjacentRepresentation(*floor, math::Direction::Down);
  }
  // Exact floor >= H proves the real bottom, not just its rounded delivery.
  const auto bottomInterval = add(scalar(*origin), scalar(q.localBounds.min.z));
  const auto topInterval = add(scalar(*origin), scalar(q.localBounds.max.z));
  if (
    !floor || !scalar(*floor) || *floor < upper || bottom->sum < upper || !bottomInterval
    || !topInterval || bottomInterval->lo < q.worldBounds.min.z
    || topInterval->hi > q.worldBounds.max.z)
  {
    return std::nullopt;
  }
  const auto gap = sub(bottomInterval, scalar(upper));
  const auto excess = gap ? add(scalar(width), scalar(gap->hi)) : std::nullopt;
  if (!excess || excess->hi > 0x1p-20)
  {
    return std::nullopt;
  }
  return Contact{*origin, upper, excess->hi};
}
#endif
} // namespace

std::optional<Contact> contact(const Query& query) noexcept
{
#if TB_SOURCE_GROUND_GEOMETRY_PLATFORM
  if (!source_prop_ground_math::currentEnvironmentAdmitted())
  {
    return std::nullopt;
  }
  const auto result = solve(query);
  return source_prop_ground_math::currentEnvironmentAdmitted() ? result : std::nullopt;
#else
  (void)query;
  return std::nullopt;
#endif
}
} // namespace tb::mdl::source_prop_ground_geometry

#if TB_SOURCE_GROUND_GEOMETRY_PLATFORM
#pragma float_control(pop)
#endif
