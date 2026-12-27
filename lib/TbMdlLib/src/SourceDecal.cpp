/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceDecal.h"

#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/EntityDefinition.h"
#include "mdl/Grid.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/SourceOverlay.h"
#include "mdl/SourceMaterialCategory.h"

#include "kd/string_compare.h"
#include "kd/string_format.h"

#include "vm/intersection.h"

#include <algorithm>
#include <cmath>
#include <variant>

namespace tb::mdl
{
// Tool materials are removed or invisible in game, apart from the solid colours.
bool isDrawnInSourceGame(const std::string& materialName)
{
  return !kdl::ci::str_is_prefix(materialName, "tools/")
         || kdl::ci::str_contains(materialName, "toolsblack")
         || kdl::ci::str_contains(materialName, "toolswhite");
}

SourceDecalAxes sourceDecalAxes(const vm::vec3d& normal)
{
  // Steeper than 45 degrees counts as a wall. There t points down.
  if (std::abs(normal.z()) > 0.70710678118654752)
  {
    const auto t = vm::normalize(vm::cross(vm::vec3d{1, 0, 0}, normal));
    return {vm::normalize(vm::cross(normal, t)), t};
  }
  const auto s = vm::normalize(vm::cross(normal, vm::vec3d{0, 0, -1}));
  return {s, vm::normalize(vm::cross(s, normal))};
}

std::vector<SourceDecalVertex> sourceDecalPolygon(
  const Brush& brush,
  const BrushFace& face,
  const vm::vec3d& origin,
  const vm::vec2d& size)
{
  const auto& plane = face.boundary();
  if (
    std::abs(plane.point_distance(origin)) > SourceDecalDistance
    || face.sourceDisplacement() || !isDrawnInSourceGame(face.materialName()) || !(size.x() > 0)
    || !(size.y() > 0))
  {
    return {};
  }

  const auto axes = sourceDecalAxes(plane.normal);
  const auto center = plane.project_point(origin);
  const auto s = axes.s * (size.x() / 2);
  const auto t = axes.t * (size.y() / 2);

  auto polygon =
    std::vector{center - s - t, center + s - t, center + s + t, center - s + t};
  if (
    vm::dot(vm::cross(polygon[2] - polygon[0], polygon[1] - polygon[0]), plane.normal)
    < 0)
  {
    std::ranges::reverse(polygon);
  }

  for (const auto& other : brush.faces())
  {
    if (&other != &face)
    {
      polygon =
        vm::polygon_clip_by_plane(other.boundary(), polygon.begin(), polygon.end());
      if (polygon.size() < 3)
      {
        return {};
      }
    }
  }

  auto result = std::vector<SourceDecalVertex>{};
  result.reserve(polygon.size());
  for (const auto& position : polygon)
  {
    const auto offset = position - center;
    result.push_back(
      {position,
       vm::vec2f{
         static_cast<float>(0.5 + vm::dot(offset, axes.s) / size.x()),
         static_cast<float>(0.5 + vm::dot(offset, axes.t) / size.y())}});
  }
  return result;
}

vm::bbox3d sourceDecalBounds(const vm::vec3d& origin, const vm::vec2d& size)
{
  return vm::bbox3d{SourceDecalDistance + vm::length(size) / 2}.translate(origin);
}

bool isDecalEntity(const EntityDefinition& definition)
{
  return definition.pointEntityDefinition
         && definition.pointEntityDefinition->decalDefinition != DecalDefinition{};
}

bool isPlacedOnSourceSurface(const EntityDefinition& definition)
{
  return isDecalEntity(definition) || definition.name == SourceOverlayClassname;
}

bool isDecalMaterialKey(const EntityDefinition& definition, const std::string& key)
{
  const auto* property = getKeyValuePropertyDefinition(definition, key);
  const auto* material =
    property ? std::get_if<PropertyValueTypes::Material>(&property->valueType) : nullptr;
  return material
         && (material->decal || isDecalEntity(definition)
             || kdl::ci::str_is_prefix(definition.name, "info_overlay"));
}

bool isDecalMaterialName(const std::string_view name)
{
  const auto slash = name.find_last_of("/\\");
  const auto file = slash == std::string_view::npos ? name : name.substr(slash + 1);
  const auto category = sourceMaterialCategory(name);
  return category == SourceMaterialCategory::Decal
         || (category == SourceMaterialCategory::World
             && (file.starts_with('{') || kdl::ci::str_contains(file, "decal")
                 || kdl::ci::str_contains(file, "overlay")));
}

bool isDecalMaterialText(const std::string_view vmt)
{
  const auto lower = kdl::str_to_lower(vmt);
  const auto text = std::string_view{lower};
  constexpr auto Separators = std::string_view{"\" \t\r\n"};

  const auto shader = text.find_first_not_of(Separators);
  if (
    shader != std::string_view::npos && text.substr(shader).starts_with("decalmodulate"))
  {
    return true;
  }

  constexpr auto Key = std::string_view{"$decal"};
  for (auto at = text.find(Key); at != std::string_view::npos;
       at = text.find(Key, at + 1))
  {
    // $decalscale and other longer keys don't count.
    const auto rest = text.substr(at + Key.size());
    const auto value = rest.find_first_not_of(Separators);
    if (value != 0 && value != std::string_view::npos && rest[value] == '1')
    {
      return true;
    }
  }
  return false;
}

std::optional<vm::vec3d> sourceDecalOrigin(
  const Grid& grid, const vm::plane3d& surface, const vm::ray3d& ray)
{
  const auto distance = vm::intersect_ray_plane(ray, surface);
  if (!distance)
  {
    return std::nullopt;
  }
  return grid.snap(vm::point_at_distance(ray, *distance), surface);
}
} // namespace tb::mdl
