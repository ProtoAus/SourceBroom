#include "mdl/SurfRamp.h"

#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/MapFormat.h"

#include "kd/result.h"

#include "vm/polygon.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

namespace tb::mdl
{
namespace
{
constexpr auto epsilon = SurfRampOptions::geometryEpsilon;
constexpr auto radians = std::numbers::pi / 180.0;

// The ordinary model target may use fast-math; reject nonfinite input by bits.
bool finite(const double v)
{
  return (std::bit_cast<uint64_t>(v) & UINT64_C(0x7ff0000000000000))
         != UINT64_C(0x7ff0000000000000);
}

bool finite(const vm::vec3d& v)
{
  return finite(v[0]) && finite(v[1]) && finite(v[2]);
}

double norm(const vm::vec3d& v)
{
  return std::sqrt(vm::dot(v, v));
}

vm::vec3d rotate(const vm::vec3d& v, const vm::vec3d& axis, const double angle)
{
  return v * std::cos(angle) + vm::cross(axis, v) * std::sin(angle)
         + axis * vm::dot(axis, v) * (1.0 - std::cos(angle));
}

vm::vec3d center(const std::vector<vm::vec3d>& points)
{
  auto result = vm::vec3d{};
  for (const auto& p : points)
  {
    result = result + p / double(points.size());
  }
  return result;
}

// Ordered strictly convex polygon, no collinear/repeated/omitted hull vertices.
bool validProfile(const std::vector<vm::vec3d>& points, const vm::vec3d& normal)
{
  auto sign = 0.0;
  for (size_t i = 0; i < points.size(); ++i)
  {
    const auto distance = vm::dot(points[i] - points[0], normal);
    if (!finite(points[i]) || !finite(distance) || std::abs(distance) > epsilon)
    {
      return false;
    }
    const auto edge = points[(i + 1) % points.size()] - points[i];
    const auto length = norm(edge);
    if (!finite(length) || length <= epsilon)
    {
      return false;
    }
    for (size_t j = 0; j < points.size(); ++j)
    {
      if (j == i || j == (i + 1) % points.size())
      {
        continue;
      }
      const auto side = vm::dot(vm::cross(edge, points[j] - points[i]), normal) / length;
      if (
        !finite(side) || std::abs(side) <= epsilon || (sign != 0.0 && side * sign <= 0.0))
      {
        return false;
      }
      sign = side > 0.0 ? 1.0 : -1.0;
    }
  }
  return true;
}

bool insideBounds(const vm::vec3d& p, const vm::bbox3d& bounds)
{
  for (size_t i = 0; i < 3; ++i)
  {
    if (p[i] < bounds.min[i] || p[i] > bounds.max[i])
    {
      return false;
    }
  }
  return true;
}

std::optional<size_t> findCap(const Brush& brush, const std::vector<vm::vec3d>& station)
{
  if (const auto face = brush.findFace(vm::polygon3d{station}, epsilon))
  {
    return face;
  }
  auto reversed = station;
  std::reverse(reversed.begin(), reversed.end());
  return brush.findFace(vm::polygon3d{reversed}, epsilon);
}

bool separated(
  const std::vector<vm::vec3d>& a, const std::vector<vm::vec3d>& b, vm::vec3d axis)
{
  const auto length = norm(axis);
  if (length < 1e-10)
  {
    return false;
  }
  axis = axis / length;
  auto amin = std::numeric_limits<double>::max();
  auto amax = -amin;
  auto bmin = amin;
  auto bmax = amax;
  // Subtract a common origin to reduce world-coordinate cancellation.
  for (const auto& p : a)
  {
    const auto d = vm::dot(p - a[0], axis);
    amin = std::min(amin, d);
    amax = std::max(amax, d);
  }
  for (const auto& p : b)
  {
    const auto d = vm::dot(p - a[0], axis);
    bmin = std::min(bmin, d);
    bmax = std::max(bmax, d);
  }
  // Require a positive gap for nonadjacent cells: ambiguous near-contact refuses.
  return amax + epsilon < bmin || bmax + epsilon < amin;
}

bool disjoint(const Brush& a, const Brush& b)
{
  for (size_t i = 0; i < 3; ++i)
  {
    if (
      a.bounds().max[i] + epsilon < b.bounds().min[i]
      || b.bounds().max[i] + epsilon < a.bounds().min[i])
    {
      return true;
    }
  }
  const auto av = a.vertexPositions();
  const auto bv = b.vertexPositions();
  for (const auto& face : a.faces())
  {
    if (separated(av, bv, face.normal()))
    {
      return true;
    }
  }
  for (const auto& face : b.faces())
  {
    if (separated(av, bv, face.normal()))
    {
      return true;
    }
  }
  for (const auto* ae : a.edges())
  {
    for (const auto* be : b.edges())
    {
      if (separated(av, bv, vm::cross(ae->vector(), be->vector())))
      {
        return true;
      }
    }
  }
  return false;
}
// VBSP's SnapVector replaces a plane normal by its axis when a component is within
// NORMAL_EPSILON (0.00001) of +-1, i.e. within about 0.26 degrees. Applied to a seam
// cap, that rotation moves the cap away from the riding faces that meet it, so the
// neighbouring cells overlap or gap at the far end of the seam and the next cap
// becomes a wall in the player's path. Exactly axial planes are unaffected.
constexpr auto vbspSnapWindow = 2e-5; // NORMAL_EPSILON plus float32 margin
constexpr auto exactAxial = 1e-12;
constexpr size_t maxAxisResamples = 16;

bool vbspWouldSnap(
  const std::vector<Brush>& brushes, const std::vector<vm::vec3d>& fixedCap)
{
  for (size_t b = 0; b < brushes.size(); ++b)
  {
    const auto& brush = brushes[b];
    const auto fixed = b == 0 ? findCap(brush, fixedCap) : std::nullopt;
    for (size_t f = 0; f < brush.faceCount(); ++f)
    {
      if (fixed && *fixed == f)
      {
        continue;
      }
      const auto normal = brush.face(f).normal();
      for (size_t i = 0; i < 3; ++i)
      {
        const auto gap = 1.0 - std::abs(normal[i]);
        if (gap > exactAxial && gap < vbspSnapWindow)
        {
          return true;
        }
      }
    }
  }
  return false;
}
} // namespace

Result<SurfRampGeometry> generateSurfRamp(
  const std::vector<vm::vec3d>& profile,
  const vm::vec3d& outwardNormal,
  const std::vector<SurfRampSection>& sections,
  const SurfRampOptions& options,
  const MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  const std::string& materialName,
  const UvAttributes& uvAttributes,
  const SurfaceAttributes& surfaceAttributes)
{
  if (
    profile.size() < 3 || profile.size() > SurfRampOptions::maxProfileVertices
    || sections.empty() || sections.size() > SurfRampOptions::maxSections)
  {
    return Error{"Surf ramp requires 3..32 profile vertices and 1..64 sections"};
  }
  if (
    !finite(outwardNormal) || norm(outwardNormal) < epsilon || !finite(worldBounds.min)
    || !finite(worldBounds.max) || !finite(options.maxSegmentLength)
    || options.maxSegmentLength <= epsilon || !finite(options.maxAngle)
    || options.maxAngle <= epsilon || options.maxAngle > 45.0 || options.maxBrushes == 0
    || options.maxBrushes > SurfRampOptions::hardMaxBrushes)
  {
    return Error{
      "Invalid surf ramp normal, bounds or sampling limits (angle <=45, brushes <=1024)"};
  }
  for (size_t i = 0; i < 3; ++i)
  {
    if (
      worldBounds.min[i] >= worldBounds.max[i]
      || !finite(worldBounds.max[i] - worldBounds.min[i]))
    {
      return Error{"Invalid surf ramp world bounds"};
    }
  }
  if (
    mapFormat == MapFormat::Unknown || !uvAttributes.valid()
    || !finite(double(uvAttributes.offset[0])) || !finite(double(uvAttributes.offset[1]))
    || !finite(double(uvAttributes.scale[0])) || !finite(double(uvAttributes.scale[1]))
    || !finite(double(uvAttributes.rotation)))
  {
    return Error{"Invalid surf ramp map format or UV attributes"};
  }
  if (surfaceAttributes.value && !finite(double(*surfaceAttributes.value)))
  {
    return Error{"Invalid surf ramp surface value"};
  }
  if (surfaceAttributes.color)
  {
    const auto channels = surfaceAttributes.color->to<RgbaF>().toVec();
    for (size_t i = 0; i < 4; ++i)
    {
      if (!finite(double(channels[i])))
      {
        return Error{"Invalid surf ramp surface color"};
      }
    }
  }
  for (const auto& point : profile)
  {
    if (!finite(point) || !insideBounds(point, worldBounds))
    {
      return Error{"Surf ramp seed leaves world bounds or is nonfinite"};
    }
  }
  if (!finite(norm(outwardNormal)))
  {
    return Error{"Surf ramp normal magnitude overflows"};
  }
  auto tangent = outwardNormal / norm(outwardNormal);
  if (!validProfile(profile, tangent))
  {
    return Error{
      "Surf ramp seed must be an ordered strictly convex planar end face perpendicular "
      "to travel"};
  }
  auto counts = std::vector<size_t>{};
  auto total = size_t{0};
  auto previousStraight = false;
  for (const auto& section : sections)
  {
    if (
      !finite(section.length) || section.length <= epsilon || !finite(section.yaw)
      || !finite(section.pitch) || !finite(section.bank))
    {
      return Error{"Surf ramp section length must be positive and all parameters finite"};
    }
    // A section without steering or bank is one planar cell. More cells would only
    // add seams, and every seam is a place a Source player trace can snag.
    const auto straight =
      section.yaw == 0.0 && section.pitch == 0.0 && section.bank == 0.0;
    if (straight && previousStraight)
    {
      counts.push_back(0); // Extend the preceding run before sampling or rounding.
      continue;
    }
    previousStraight = straight;
    // Sum bounds rotation-vector magnitude; smoothstep bank's peak derivative is 1.5.
    const auto count = straight ? 1.0
                                : std::ceil(
                                    std::max(
                                      section.length / options.maxSegmentLength,
                                      (std::abs(section.yaw) + std::abs(section.pitch)
                                       + 1.5 * std::abs(section.bank))
                                        / options.maxAngle));
    if (!finite(count) || count > double(options.maxBrushes - total))
    {
      return Error{"Surf ramp exceeds brush sampling budget"};
    }
    counts.push_back(std::max(size_t{1}, size_t(count)));
    total += counts.back();
    if (total > options.maxBrushes)
    {
      return Error{"Surf ramp exceeds brush sampling budget"};
    }
  }

  auto geometry = SurfRampGeometry{};
  geometry.stations.push_back(profile);
  geometry.tangents.push_back(tangent);
  geometry.brushes.reserve(total);
  auto routeCenter = center(profile);
  auto offsets = profile;
  for (auto& p : offsets)
  {
    p = p - routeCenter;
  }
  const auto builder =
    BrushBuilder{mapFormat, worldBounds, uvAttributes, surfaceAttributes};

  struct SectionCells
  {
    std::vector<Brush> brushes;
    std::vector<std::vector<vm::vec3d>> stations;
    std::vector<vm::vec3d> tangents;
    vm::vec3d endCenter;
    vm::vec3d endTangent;
    std::vector<vm::vec3d> endOffsets;
  };
  // Builds one section from the committed route end without changing it, so the
  // same section can be resampled with a different cell count.
  const auto buildSection =
    [&](const SurfRampSection& section, const size_t count) -> Result<SectionCells> {
    auto cells = SectionCells{{}, {}, {}, routeCenter, tangent, offsets};
    auto right = vm::cross(tangent, vm::vec3d{0, 0, 1});
    if (norm(right) < epsilon)
    {
      right = offsets[1] - offsets[0];
    }
    right = right / norm(right);
    const auto rotationVector =
      radians * (vm::vec3d{0, 0, section.yaw} + right * section.pitch);
    const auto angle = norm(rotationVector);
    const auto axis = angle > 0.0 ? rotationVector / angle : right;
    const auto parallel = axis * vm::dot(axis, tangent);
    const auto perpendicular = tangent - parallel;
    for (size_t step = 1; step <= count; ++step)
    {
      const auto& previousStation =
        cells.stations.empty() ? geometry.stations.back() : cells.stations.back();
      const auto& previousTangent =
        cells.tangents.empty() ? geometry.tangents.back() : cells.tangents.back();
      const auto t = double(step) / double(count);
      const auto a = angle * t;
      const auto nextTangent = rotate(tangent, axis, a);
      // Stable sinc and (1-cos)/angle, including the straight limit.
      const auto sinc = std::abs(a) < 1e-5 ? 1.0 - a * a / 6.0 : std::sin(a) / a;
      const auto cosc =
        std::abs(a) < 1e-5 ? a / 2.0 - a * a * a / 24.0 : (1.0 - std::cos(a)) / a;
      const auto nextCenter =
        routeCenter
        + section.length * t
            * (parallel + perpendicular * sinc + vm::cross(axis, tangent) * cosc);
      auto station = std::vector<vm::vec3d>{};
      for (size_t i = 0; i < offsets.size(); ++i)
      {
        // Cancel the helix frame's spin around travel to obtain parallel transport.
        const auto transported =
          rotate(rotate(offsets[i], tangent, -vm::dot(axis, tangent) * a), axis, a);
        const auto offset = rotate(
          transported, nextTangent, section.bank * radians * t * t * (3.0 - 2.0 * t));
        cells.endOffsets[i] = offset;
        auto point = nextCenter + offset;
        if (options.snapToIntegers)
        {
          for (size_t j = 0; j < 3; ++j)
          {
            point[j] = std::round(point[j]);
          }
        }
        station.push_back(point);
      }
      // Rounded cap normal may differ from travel, but it must remain planar.
      auto capNormal = vm::cross(station[1] - station[0], station[2] - station[0]);
      if (!finite(capNormal) || norm(capNormal) <= epsilon)
      {
        return Error{"Surf ramp station collapsed"};
      }
      capNormal = capNormal / norm(capNormal);
      if (!validProfile(station, capNormal))
      {
        return Error{"Surf ramp station is nonplanar or degenerate after rounding"};
      }
      auto points = previousStation;
      points.insert(points.end(), station.begin(), station.end());
      for (const auto& p : points)
      {
        if (!finite(p) || !insideBounds(p, worldBounds))
        {
          return Error{"Surf ramp leaves world bounds or overflows"};
        }
      }
      auto result = builder.createBrush(points, materialName);
      if (result.is_error())
      {
        return Error{"Surf ramp cell hull could not be built"};
      }
      auto brush = std::move(result) | kdl::value();
      if (
        !brush.closed() || !brush.fullySpecified() || !findCap(brush, previousStation)
        || !findCap(brush, station))
      {
        return Error{
          "Surf ramp cell folds or hull does not preserve both full station caps"};
      }
      const auto firstCap = findCap(brush, previousStation);
      const auto lastCap = findCap(brush, station);
      if (
        !firstCap || !lastCap || *firstCap == *lastCap
        || vm::dot(brush.face(*firstCap).normal(), previousTangent) > -epsilon
        || vm::dot(brush.face(*lastCap).normal(), nextTangent) < epsilon)
      {
        return Error{"Surf ramp cell has reversed or zero-volume caps"};
      }
      auto volume = 0.0;
      const auto origin = points.front();
      for (const auto& face : brush.faces())
      {
        const auto vertices = face.vertexPositions();
        for (size_t i = 1; i + 1 < vertices.size(); ++i)
        {
          volume += vm::dot(
                      vertices[0] - origin,
                      vm::cross(vertices[i] - origin, vertices[i + 1] - origin))
                    / 6.0;
        }
      }
      if (!finite(volume) || std::abs(volume) <= epsilon * epsilon * epsilon)
      {
        return Error{"Surf ramp cell has no positive finite volume"};
      }
      // Adjacent convex hulls with the same full supporting cap and opposite
      // halfspaces intersect only in that cap. Verify the halfspace orientation.
      const auto* previous = !cells.brushes.empty()      ? &cells.brushes.back()
                             : !geometry.brushes.empty() ? &geometry.brushes.back()
                                                         : nullptr;
      if (previous)
      {
        const auto shared = findCap(*previous, previousStation);
        if (
          !shared
          || vm::dot(previous->face(*shared).normal(), brush.face(*firstCap).normal())
               > -1.0 + epsilon)
        {
          return Error{"Surf ramp adjacent cells do not have opposite supporting caps"};
        }
      }
      const auto earlier = geometry.brushes.size() + cells.brushes.size();
      for (size_t i = 0; i + 1 < earlier; ++i)
      {
        const auto& other = i < geometry.brushes.size()
                              ? geometry.brushes[i]
                              : cells.brushes[i - geometry.brushes.size()];
        if (!disjoint(brush, other))
        {
          return Error{"Surf ramp nonadjacent cells overlap or have ambiguous contact"};
        }
      }
      cells.brushes.push_back(std::move(brush));
      cells.stations.push_back(std::move(station));
      cells.tangents.push_back(nextTangent);
      cells.endCenter = nextCenter;
      cells.endTangent = nextTangent;
    }
    return cells;
  };

  for (size_t sectionIndex = 0; sectionIndex < sections.size(); ++sectionIndex)
  {
    auto section = sections[sectionIndex];
    const auto first = sectionIndex;
    while (sectionIndex + 1 < sections.size() && counts[sectionIndex + 1] == 0)
    {
      section.length += sections[++sectionIndex].length;
    }
    if (!finite(section.length))
    {
      return Error{"Surf ramp straight run overflows"};
    }
    auto built = buildSection(section, counts[first]);
    if (built.is_error())
    {
      return std::get<Error>(built.error());
    }
    auto cells = std::move(built) | kdl::value();
    // VBSP snaps any plane within its axis window onto the axis. Only the cap this
    // section starts from is fixed; resample the rest with more cells instead of
    // emitting planes the compiler would rotate out of their shared seams.
    const auto& incoming = geometry.stations.back();
    // Straight runs have no angular samples to adjust.
    const auto curved = section.yaw != 0 || section.pitch != 0 || section.bank != 0;
    if (curved && vbspWouldSnap(cells.brushes, incoming))
    {
      const auto spare = options.maxBrushes - total;
      for (size_t extra = 1; extra <= maxAxisResamples && extra <= spare; ++extra)
      {
        auto retry = buildSection(section, counts[first] + extra);
        if (retry.is_success())
        {
          auto candidate = std::move(retry) | kdl::value();
          if (!vbspWouldSnap(candidate.brushes, incoming))
          {
            total += extra;
            cells = std::move(candidate);
            break;
          }
        }
      }
    }
    for (auto& brush : cells.brushes)
    {
      geometry.brushes.push_back(std::move(brush));
    }
    for (auto& station : cells.stations)
    {
      geometry.stations.push_back(std::move(station));
    }
    geometry.tangents.insert(
      geometry.tangents.end(), cells.tangents.begin(), cells.tangents.end());
    routeCenter = cells.endCenter;
    tangent = cells.endTangent;
    offsets = std::move(cells.endOffsets);
    geometry.sectionEndStations.insert(
      geometry.sectionEndStations.end(),
      sectionIndex - first + 1,
      geometry.stations.size() - 1);
  }
  return geometry;
}
} // namespace tb::mdl
