/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceOverlay.h"

#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/Entity.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityProperties.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/SourceDisplacement.h"

#include "kd/reflection_impl.h"
#include "kd/string_compare.h"

#include "vm/bbox_io.h" // IWYU pragma: keep
#include "vm/intersection.h"
#include "vm/mat_ext.h"
#include "vm/vec_io.h" // IWYU pragma: keep

#include <fmt/format.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <ranges>
#include <span>
#include <utility>

namespace tb::mdl
{
namespace
{
// VBSP refuses overlays with more faces.
constexpr auto MaxSides = size_t{64};
constexpr auto MinimumArea = 0.01;

struct Keys
{
  static constexpr auto Origin = "BasisOrigin";
  static constexpr auto U = "BasisU";
  static constexpr auto V = "BasisV";
  static constexpr auto Normal = "BasisNormal";
  static constexpr auto Corners = std::array{"uv0", "uv1", "uv2", "uv3"};
  static constexpr auto StartU = "StartU";
  static constexpr auto EndU = "EndU";
  static constexpr auto StartV = "StartV";
  static constexpr auto EndV = "EndV";
  static constexpr auto Sides = "sides";
};

// Source ignores the case of keys. Fails if a key is there twice: it is not clear then
// which one counts.
const EntityProperty* findProperty(
  const Entity& entity, const std::string_view key, bool& ambiguous)
{
  const auto matches = [&](const auto& property) {
    return kdl::ci::str_is_equal(property.key(), key);
  };
  const auto& properties = entity.properties();
  const auto it = std::ranges::find_if(properties, matches);
  if (it == properties.end())
  {
    return nullptr;
  }
  ambiguous |= std::any_of(std::next(it), properties.end(), matches);
  return &*it;
}

bool readNumbers(std::string_view text, std::span<double> numbers)
{
  constexpr auto Whitespace = std::string_view{" \t"};
  for (auto& number : numbers)
  {
    const auto first = text.find_first_not_of(Whitespace);
    if (first == std::string_view::npos)
    {
      return false;
    }
    text.remove_prefix(first);
    const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || !std::isfinite(number))
    {
      return false;
    }
    text.remove_prefix(size_t(end - text.data()));
    if (!text.empty() && Whitespace.find(text.front()) == std::string_view::npos)
    {
      return false;
    }
  }
  return text.find_first_not_of(Whitespace) == std::string_view::npos;
}

std::optional<std::vector<std::string>> readSides(const std::string_view text)
{
  auto result = std::vector<std::string>{};
  for (const auto part : std::views::split(text, ' '))
  {
    const auto side = std::string_view{part.begin(), part.end()};
    if (side.find_first_not_of("0123456789") != std::string_view::npos)
    {
      return std::nullopt;
    }
    if (!side.empty())
    {
      result.emplace_back(side);
    }
  }
  return result;
}

double rounded(const double number, const double scale)
{
  const auto result = std::round(number * scale) / scale;
  return result == 0.0 ? 0.0 : result; // no negative zero
}

std::string positionText(const vm::vec3d& position)
{
  constexpr auto scale = 10000.0;
  return fmt::format(
    "{} {} {}",
    rounded(position.x(), scale),
    rounded(position.y(), scale),
    rounded(position.z(), scale));
}

std::string axisText(const vm::vec3d& axis)
{
  constexpr auto scale = 1000000.0;
  return fmt::format(
    "{} {} {}",
    rounded(axis.x(), scale),
    rounded(axis.y(), scale),
    rounded(axis.z(), scale));
}

std::string keyFor(
  const Entity& entity, const EntityDefinition* definition, const std::string_view key)
{
  auto ambiguous = false;
  if (const auto* property = findProperty(entity, key, ambiguous))
  {
    return property->key();
  }
  if (definition)
  {
    const auto& properties = definition->propertyDefinitions;
    const auto it = std::ranges::find_if(properties, [&](const auto& property) {
      return kdl::ci::str_is_equal(property.key, key);
    });
    if (it != properties.end())
    {
      return it->key;
    }
  }
  return std::string{key};
}

struct Axes
{
  vm::vec3d u;
  vm::vec3d v;
};

Axes uprightAxes(const vm::vec3d& normal)
{
  const auto axes = sourceDecalAxes(normal);
  return {axes.s, -axes.t};
}

std::pair<vm::vec2d, vm::vec2d> extentOf(const std::array<vm::vec2d, 4>& corners)
{
  auto min = corners[0];
  auto max = corners[0];
  for (const auto& corner : corners)
  {
    min = vm::min(min, corner);
    max = vm::max(max, corner);
  }
  return {min, max};
}

vm::vec2d inAxes(const vm::vec3d& offset, const vm::vec3d& u, const vm::vec3d& v)
{
  return {vm::dot(offset, u), vm::dot(offset, v)};
}

double areaOf(const std::vector<SourceDecalVertex>& polygon)
{
  auto result = 0.0;
  for (size_t i = 2; i < polygon.size(); ++i)
  {
    result += vm::length(
                vm::cross(
                  polygon[i - 1].position - polygon[0].position,
                  polygon[i].position - polygon[0].position))
              / 2.0;
  }
  return result;
}

// As seen from outside, which is how surfaces are drawn.
bool isClockwise(const std::vector<SourceDecalVertex>& polygon, const vm::vec3d& normal)
{
  auto sum = vm::vec3d{};
  for (size_t i = 2; i < polygon.size(); ++i)
  {
    sum = sum
          + vm::cross(
            polygon[i - 1].position - polygon[0].position,
            polygon[i].position - polygon[0].position);
  }
  return vm::dot(sum, normal) < 0.0;
}

// The planes through the edges of a triangle along the given direction, facing outward.
std::optional<std::array<vm::plane3d, 3>> trianglePrism(
  const std::array<vm::vec3d, 3>& triangle, const vm::vec3d& direction)
{
  auto result = std::array<vm::plane3d, 3>{};
  for (size_t i = 0; i < 3; ++i)
  {
    const auto& from = triangle[i];
    const auto& to = triangle[(i + 1) % 3];
    const auto& other = triangle[(i + 2) % 3];
    auto normal = vm::cross(to - from, direction);
    const auto length = vm::length(normal);
    if (length < 1e-6)
    {
      return std::nullopt;
    }
    normal = normal / length;
    const auto side = vm::dot(other - from, normal);
    if (std::abs(side) < 1e-6)
    {
      return std::nullopt;
    }
    result[i] = vm::plane3d{from, side > 0.0 ? -normal : normal};
  }
  return result;
}

// Whether a point in the plane of the face lies on it.
bool isOnFace(const Brush& brush, const BrushFace& face, const vm::vec3d& point)
{
  return std::ranges::all_of(brush.faces(), [&](const auto& other) {
    return &other == &face || other.boundary().point_distance(point) <= 0.01;
  });
}
} // namespace

kdl_reflect_impl(SourceOverlay);

std::array<vm::vec3d, 4> SourceOverlay::positions() const
{
  auto result = std::array<vm::vec3d, 4>{};
  std::ranges::transform(corners, result.begin(), [&](const auto& corner) {
    return origin + u * corner.x() + v * corner.y();
  });
  return result;
}

vm::bbox3d SourceOverlay::bounds() const
{
  constexpr auto Thickness = 4.0;

  const auto back = positions();
  auto front = back;
  for (auto& position : front)
  {
    position = position + normal * Thickness;
  }
  return vm::merge(
    vm::bbox3d::merge_all(back.begin(), back.end()),
    vm::bbox3d::merge_all(front.begin(), front.end()));
}

vm::vec2d SourceOverlay::size() const
{
  const auto [min, max] = extentOf(corners);
  return max - min;
}

bool isSourceOverlay(const Entity& entity)
{
  return entity.classname() == SourceOverlayClassname;
}

std::optional<SourceOverlay> readSourceOverlay(const Entity& entity)
{
  if (!isSourceOverlay(entity))
  {
    return std::nullopt;
  }

  auto valid = true;
  auto ambiguous = false;
  const auto numbers = [&](const std::string_view key, const std::span<double> target) {
    const auto* property = findProperty(entity, key, ambiguous);
    valid = valid && property && readNumbers(property->value(), target);
  };
  const auto vector = [&](const std::string_view key) {
    auto result = std::array<double, 3>{};
    numbers(key, result);
    return vm::vec3d{result[0], result[1], result[2]};
  };
  const auto number = [&](const std::string_view key) {
    auto result = std::array<double, 1>{};
    numbers(key, result);
    return result[0];
  };

  auto result = SourceOverlay{};
  result.origin = vector(Keys::Origin);
  result.u = vector(Keys::U);
  result.v = vector(Keys::V);
  result.normal = vector(Keys::Normal);
  for (size_t i = 0; i < result.corners.size(); ++i)
  {
    result.corners[i] = vector(Keys::Corners[i]).xy();
  }
  result.start = {number(Keys::StartU), number(Keys::StartV)};
  result.end = {number(Keys::EndU), number(Keys::EndV)};

  const auto* sidesProperty = findProperty(entity, Keys::Sides, ambiguous);
  // Hammer leaves the key out if the overlay is on no sides.
  auto sides = readSides(sidesProperty ? sidesProperty->value() : "");
  if (!valid || ambiguous || !sides)
  {
    return std::nullopt;
  }
  result.sides = *std::move(sides);
  return result;
}

void writeSourceOverlay(
  Entity& entity, const SourceOverlay& overlay, const EntityDefinition* definition)
{
  const auto before = readSourceOverlay(entity);
  const auto write = [&](const std::string_view key, std::string value) {
    entity.addOrUpdateProperty(keyFor(entity, definition, key), std::move(value));
  };
  const auto differs = [&](const auto& member) {
    return !before || !vm::is_equal(member(*before), member(overlay), 0.00001);
  };

  if (differs([](const auto& o) { return o.origin; }))
  {
    write(Keys::Origin, positionText(overlay.origin));
    const auto origin = before && entity.hasProperty(EntityPropertyKeys::Origin)
                          ? entity.origin() + (overlay.origin - before->origin)
                          : overlay.origin;
    entity.addOrUpdateProperty(EntityPropertyKeys::Origin, positionText(origin));
  }
  if (differs([](const auto& o) { return o.u; }))
  {
    write(Keys::U, axisText(overlay.u));
  }
  if (differs([](const auto& o) { return o.v; }))
  {
    write(Keys::V, axisText(overlay.v));
  }
  if (differs([](const auto& o) { return o.normal; }))
  {
    write(Keys::Normal, axisText(overlay.normal));
  }
  for (size_t i = 0; i < overlay.corners.size(); ++i)
  {
    if (differs([&](const auto& o) { return o.corners[i]; }))
    {
      write(Keys::Corners[i], positionText({overlay.corners[i], 0.0}));
    }
  }
  const auto writeRange = [&](const auto& startKey, const auto& endKey, const size_t i) {
    // One key at a time: swapping both is the common case, but one alone can differ.
    if (!before || before->start[i] != overlay.start[i])
    {
      write(startKey, fmt::format("{}", overlay.start[i]));
    }
    if (!before || before->end[i] != overlay.end[i])
    {
      write(endKey, fmt::format("{}", overlay.end[i]));
    }
  };
  writeRange(Keys::StartU, Keys::EndU, 0);
  writeRange(Keys::StartV, Keys::EndV, 1);
  if (!before || before->sides != overlay.sides)
  {
    write(Keys::Sides, fmt::format("{}", fmt::join(overlay.sides, " ")));
  }
}

SourceOverlay makeSourceOverlay(
  const vm::vec3d& origin, const vm::vec3d& normal, const vm::vec2d& size)
{
  const auto axes = uprightAxes(normal);
  const auto x = size.x() / 2.0;
  const auto y = size.y() / 2.0;
  return {
    origin,
    axes.u,
    axes.v,
    normal,
    {vm::vec2d{-x, -y}, vm::vec2d{-x, y}, vm::vec2d{x, y}, vm::vec2d{x, -y}},
    // v points up, but images begin at their top.
    {0.0, 1.0},
    {1.0, 0.0},
    {}};
}

SourceOverlay resizeSourceOverlay(SourceOverlay overlay, const vm::vec2d& size)
{
  const auto [min, max] = extentOf(overlay.corners);
  const auto center = (min + max) / 2.0;
  const auto half = size / 2.0;
  overlay.corners = {
    center - half,
    center + vm::vec2d{-half.x(), half.y()},
    center + half,
    center + vm::vec2d{half.x(), -half.y()}};
  return overlay;
}

std::optional<SourceOverlay> transformSourceOverlay(
  const SourceOverlay& overlay, const vm::mat4x4d& transformation)
{
  auto result = overlay;
  result.origin = transformation * overlay.origin;

  const auto linear = vm::strip_translation(transformation);
  if (linear == vm::mat4x4d::identity())
  {
    return result;
  }

  const auto u = linear * overlay.u;
  const auto v = linear * overlay.v;
  auto normal = vm::cross(u, v);
  if (vm::length(u) < 1e-6 || vm::length(v) < 1e-6 || vm::length(normal) < 1e-6)
  {
    return std::nullopt;
  }
  normal = vm::normalize(normal);
  if (vm::dot(normal, linear * overlay.normal) < 0.0)
  {
    normal = -normal;
  }

  auto positions = overlay.positions();
  for (auto& position : positions)
  {
    position = transformation * position;
  }

  const auto wasRightHanded =
    vm::dot(vm::cross(overlay.u, overlay.v), overlay.normal) > 0.0;
  const auto isRightHanded = vm::dot(vm::cross(u, v), normal) > 0.0;
  const auto mirrored = wasRightHanded != isRightHanded;
  if (mirrored)
  {
    // Every position keeps its place in the image, and the corners stay clockwise.
    std::swap(positions[0], positions[3]);
    std::swap(positions[1], positions[2]);
    std::swap(result.start[0], result.end[0]);
  }

  result.normal = normal;
  result.u = vm::normalize(mirrored ? -u : u);
  result.v = vm::normalize(vm::cross(normal, result.u));
  if (vm::dot(result.v, v) < 0.0)
  {
    result.v = -result.v; // left-handed before and after
  }
  for (size_t i = 0; i < positions.size(); ++i)
  {
    result.corners[i] = inAxes(positions[i] - result.origin, result.u, result.v);
  }
  return result;
}

SourceOverlay alignSourceOverlay(SourceOverlay overlay, const BrushFace& face)
{
  const auto& plane = face.boundary();
  overlay.origin = plane.project_point(overlay.origin);
  if (!vm::is_equal(overlay.normal, plane.normal, 1e-6))
  {
    const auto from = uprightAxes(overlay.normal);
    const auto to = uprightAxes(plane.normal);
    const auto turn = [&](const vm::vec3d& axis) {
      return vm::normalize(to.u * vm::dot(axis, from.u) + to.v * vm::dot(axis, from.v));
    };
    overlay.u = turn(overlay.u);
    overlay.v = turn(overlay.v);
    overlay.normal = plane.normal;
  }
  return overlay;
}

std::vector<std::vector<SourceDecalVertex>> sourceOverlayPolygons(
  const SourceOverlay& overlay, const Brush& brush, const BrushFace& face)
{
  const auto& plane = face.boundary();
  const auto& displacement = face.sourceDisplacement();
  const auto facing = vm::dot(plane.normal, overlay.normal);
  if (facing < 0.01 || !isDrawnInSourceGame(face.materialName()))
  {
    return {};
  }
  // The other sides of a displacement brush are not drawn.
  if (!displacement && std::ranges::any_of(brush.faces(), [](const auto& other) {
        return other.sourceDisplacement() != nullptr;
      }))
  {
    return {};
  }

  const auto positions = overlay.positions();
  const auto uvs = std::array{
    vm::vec2d{overlay.start.x(), overlay.start.y()},
    vm::vec2d{overlay.start.x(), overlay.end.y()},
    vm::vec2d{overlay.end.x(), overlay.end.y()},
    vm::vec2d{overlay.end.x(), overlay.start.y()}};

  auto surfaces = std::vector<std::vector<vm::vec3d>>{};
  if (displacement)
  {
    const auto& indices = displacement->indices();
    const auto& points = displacement->positions();
    for (size_t i = 0; i + 2 < indices.size(); i += 3)
    {
      surfaces.push_back(
        {points[indices[i]], points[indices[i + 1]], points[indices[i + 2]]});
    }
  }
  else
  {
    surfaces.push_back(face.vertexPositions());
  }

  auto result = std::vector<std::vector<SourceDecalVertex>>{};
  for (const auto& triangle :
       {std::array<size_t, 3>{0, 1, 2}, std::array<size_t, 3>{0, 2, 3}})
  {
    const auto [a, b, c] = triangle;
    const auto prism =
      trianglePrism({positions[a], positions[b], positions[c]}, overlay.normal);
    if (!prism)
    {
      continue;
    }
    // Texture coordinates depend linearly on the position within the triangle, seen along
    // the normal of the overlay.
    const auto ab = positions[b] - positions[a];
    const auto ac = positions[c] - positions[a];
    const auto area = vm::dot(vm::cross(ab, ac), overlay.normal);
    for (const auto& surface : surfaces)
    {
      auto polygon = surface;
      for (const auto& side : *prism)
      {
        polygon = vm::polygon_clip_by_plane(side, polygon.begin(), polygon.end());
        if (polygon.size() < 3)
        {
          break;
        }
      }
      if (polygon.size() < 3)
      {
        continue;
      }
      auto vertices = std::vector<SourceDecalVertex>{};
      vertices.reserve(polygon.size());
      for (const auto& position : polygon)
      {
        const auto at = position - positions[a];
        const auto s = vm::dot(vm::cross(at, ac), overlay.normal) / area;
        const auto t = vm::dot(vm::cross(ab, at), overlay.normal) / area;
        vertices.push_back(
          {position, vm::vec2f{uvs[a] + (uvs[b] - uvs[a]) * s + (uvs[c] - uvs[a]) * t}});
      }
      if (areaOf(vertices) > MinimumArea)
      {
        if (!isClockwise(vertices, plane.normal))
        {
          std::ranges::reverse(vertices);
        }
        result.push_back(std::move(vertices));
      }
    }
  }
  return result;
}

const SourceOverlaySurface* findSourceOverlaySurface(
  const SourceOverlay& overlay, const std::vector<SourceOverlaySurface>& surfaces)
{
  const SourceOverlaySurface* result = nullptr;
  auto best = std::numeric_limits<double>::max();
  for (const auto& surface : surfaces)
  {
    const auto& plane = surface.face->boundary();
    const auto distance = std::abs(plane.point_distance(overlay.origin));
    if (
      distance > SourceOverlayReach || !isDrawnInSourceGame(surface.face->materialName()))
    {
      continue;
    }
    // Where surfaces meet, take the one that the overlay already faces like.
    auto cost = distance + (1.0 - vm::dot(plane.normal, overlay.normal)) / 2.0;
    if (!isOnFace(*surface.brush, *surface.face, plane.project_point(overlay.origin)))
    {
      // The middle of the image can hang over an edge.
      if (sourceOverlayPolygons(overlay, *surface.brush, *surface.face).empty())
      {
        continue;
      }
      cost += SourceOverlayReach;
    }
    if (cost < best)
    {
      best = cost;
      result = &surface;
    }
  }
  return result;
}

std::vector<std::string> coveredSourceOverlaySides(
  const SourceOverlay& overlay,
  const SourceOverlaySurface& surface,
  const std::vector<SourceOverlaySurface>& surfaces)
{
  const auto& plane = surface.face->boundary();
  const auto anchor = plane.project_point(overlay.origin);
  auto result = std::vector<std::string>{};
  for (const auto& other : surfaces)
  {
    const auto& otherPlane = other.face->boundary();
    if (
      !other.side.empty() && vm::is_equal(plane.normal, otherPlane.normal, 0.001)
      && std::abs(otherPlane.point_distance(anchor)) < 0.1
      && !sourceOverlayPolygons(overlay, *other.brush, *other.face).empty())
    {
      result.push_back(other.side);
    }
  }
  std::ranges::sort(result, [](const auto& lhs, const auto& rhs) {
    return std::pair{lhs.size(), lhs} < std::pair{rhs.size(), rhs};
  });
  const auto [first, last] = std::ranges::unique(result);
  result.erase(first, last);
  if (result.size() > MaxSides)
  {
    result.resize(MaxSides);
  }
  return result;
}
} // namespace tb::mdl
