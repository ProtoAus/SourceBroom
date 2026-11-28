/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mdl/Map_SourceProps.h"

#include "SourcePropGroundGeometry.h"

#include "fs/File.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TraversalMode.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityModel.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EntityNode.h"
#include "mdl/GameFileSystem.h"
#include "mdl/SourceModelReader.h"
#include "mdl/Hit.h"
#include "mdl/HitAdapter.h"
#include "mdl/HitFilter.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Picking.h"
#include "mdl/NodeContents.h"
#include "mdl/PickResult.h"
#include "mdl/Transaction.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/string_compare.h"

#include "vm/mat_ext.h"
#include "vm/quat.h"
#include "vm/vec_io.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace tb::mdl
{
namespace
{
bool validYaw(const double yaw)
{
  return std::isfinite(yaw) && yaw >= -360.0 && yaw <= 360.0;
}
double normalizedYaw(const double yaw)
{
  const auto result = yaw - 360.0 * std::floor((yaw + 180.0) / 360.0);
  return result == 0.0 ? 0.0 : result;
}
bool writeYaw(Map& map, const EntityNode& prop, const double yaw)
{
  const auto desired = vm::vec3d{0, normalizedYaw(yaw), 0};
  const auto* token = prop.entity().property("angles");
  const auto actual =
    token ? vm::parse<double, 3>(*token) : std::optional<vm::vec3d>{vm::vec3d{0, 0, 0}};
  if (
    actual && actual->x() == 0 && actual->z() == 0 && std::isfinite(actual->y())
    && normalizedYaw(actual->y()) == desired.y())
  {
    return true;
  }
  auto buffer = std::array<char, 64>{};
  const auto converted = std::to_chars(
    buffer.data(),
    buffer.data() + buffer.size(),
    desired.y(),
    std::chars_format::general,
    std::numeric_limits<double>::max_digits10);
  return converted.ec == std::errc{}
         && setEntityProperty(
           map, "angles", "0 " + std::string{buffer.data(), converted.ptr} + " 0");
}
bool writeAbsoluteOrigin(Map& map, const vm::vec3d& position)
{
  auto text = std::string{};
  for (size_t axis = 0; axis < 3; ++axis)
  {
    auto buffer = std::array<char, 64>{};
    const auto converted = std::to_chars(
      buffer.data(),
      buffer.data() + buffer.size(),
      position[axis],
      std::chars_format::general,
      std::numeric_limits<double>::max_digits10);
    if (converted.ec != std::errc{})
    {
      return false;
    }
    if (axis != 0)
    {
      text += ' ';
    }
    text.append(buffer.data(), converted.ptr);
  }
  return setEntityProperty(map, "origin", text);
}
bool ready(const Map& map)
{
  return map.worldNode().mapFormat() == MapFormat::SourceVMF
         && !map.isReadOnlyVmfPreview() && map.isCurrentDocumentStateObservable()
         && !map.commandProcessor().isTransactionActive();
}
bool available(const Map& map, const std::filesystem::path& path)
{
  if (
    !isSourceModelPath(path) || map.gameFileSystem().pathInfo(path) != fs::PathInfo::File)
  {
    return false;
  }
  const auto result = map.gameFileSystem().openFile(path);
  if (result.is_error())
  {
    return false;
  }
  const auto file = result | kdl::value();
  if (file->size() < 156)
  {
    return false;
  }
  auto header = std::array<char, 8>{};
  try
  {
    file->reader().read(header.data(), header.size());
  }
  catch (const std::exception&)
  {
    return false;
  }
  const auto version = uint32_t(static_cast<unsigned char>(header[4]))
                       | (uint32_t(static_cast<unsigned char>(header[5])) << 8)
                       | (uint32_t(static_cast<unsigned char>(header[6])) << 16)
                       | (uint32_t(static_cast<unsigned char>(header[7])) << 24);
  return std::string_view{header.data(), 4} == "IDST"
         && (version == 44 || version == 48 || version == 49);
}
bool hasCatalogueGeometry(const fs::FileSystem& fs, const std::filesystem::path& path)
{
  try
  {
    auto opened = fs.openFile(path);
    if (opened.is_error())
    {
      return true;
    }
    const auto file = std::move(opened) | kdl::value();
    if (file->size() > SourceModelMaxFileSize)
    {
      return true;
    }
    auto bytes = std::string(file->size(), '\0');
    file->reader().read(bytes.data(), bytes.size());
    return classifySourceModelGeometry(bytes) != SourceModelGeometryKind::Empty;
  }
  catch (const std::exception&)
  {
    // Broken/unsupported models remain available for their real load diagnostic.
    return true;
  }
}
bool propClass(const std::string_view name)
{
  return kdl::ci::str_is_prefix(name, "prop_") && name.size() > 5;
}
bool appearanceValue(const Entity& entity, const std::string& key, const uint32_t desired)
{
  const auto* token = entity.property(key);
  if (!token)
  {
    return desired == 0;
  }
  auto value = uint32_t{};
  const auto parsed =
    std::from_chars(token->data(), token->data() + token->size(), value);
  return parsed.ec == std::errc{} && parsed.ptr == token->data() + token->size()
         && value == desired;
}
bool writeAppearance(
  Map& map, const EntityNode& prop, const SourcePropAppearance appearance)
{
  for (const auto& [key, value] :
       {std::pair{std::string{"skin"}, appearance.skin},
        std::pair{std::string{"body"}, appearance.body}})
  {
    if (
      !appearanceValue(prop.entity(), key, value)
      && !setEntityProperty(map, key, std::to_string(value)))
    {
      return false;
    }
  }
  return true;
}
bool validAppearance(
  const Map& map,
  const std::filesystem::path& model,
  const SourcePropAppearance appearance)
{
  const auto options = sourcePropAppearanceOptions(map, model);
  return options.is_success() && appearance.skin < options.value().skins
         && appearance.body <= uint32_t(std::numeric_limits<int32_t>::max());
}
} // namespace

vm::mat4x4d sourcePropPlacementRotation(const double yaw)
{
  if (!validYaw(yaw))
  {
    throw std::invalid_argument{
      "Placement yaw must be finite and within [-360, 360] degrees"};
  }
  const auto angle = normalizedYaw(yaw);
  if (angle == 0.0)
  {
    return vm::mat4x4d::identity();
  }
  if (angle == 90.0)
  {
    return vm::mat4x4d::rot_90_z_ccw();
  }
  if (angle == -90.0)
  {
    return vm::mat4x4d::rot_90_z_cw();
  }
  if (angle == -180.0)
  {
    return vm::mat4x4d::rot_180_z();
  }
  return vm::rotation_matrix(vm::quatd{vm::vec3d{0, 0, 1}, vm::to_radians(angle)});
}

bool isSourceModelPath(const std::filesystem::path& path)
{
  if (path.empty() || path.is_absolute())
  {
    return false;
  }
  const auto text = path.generic_string();
  if (
    text.size() > 1024 || text.find_first_of(":\\") != std::string::npos
    || std::ranges::any_of(text, [](const unsigned char c) { return c < 32 || c == 127; })
    || !kdl::ci::str_is_prefix(text, "models/")
    || !kdl::ci::str_is_equal(path.extension().string(), ".mdl"))
  {
    return false;
  }
  for (const auto& part : path)
  {
    if (part.empty() || part == "." || part == "..")
    {
      return false;
    }
  }
  return true;
}
Result<std::vector<std::filesystem::path>> sourceModelPaths(const Map& map)
{
  if (map.worldNode().mapFormat() != MapFormat::SourceVMF)
  {
    return Error{"Model browsing requires a native Source document"};
  }
  return sourceModelPaths(map.gameFileSystem(), std::stop_token{});
}
Result<std::vector<std::filesystem::path>> sourceModelPaths(
  const fs::FileSystem& fileSystem, const std::stop_token stopToken)
{
  return fileSystem.queryPathInfo("models", stopToken)
         | kdl::and_then(
           [&](const fs::PathInfo info) -> Result<std::vector<std::filesystem::path>> {
             if (stopToken.stop_requested())
             {
               return Error{"Source model catalogue cancelled"};
             }
             if (info == fs::PathInfo::Unknown)
             {
               return std::vector<std::filesystem::path>{};
             }
             return fileSystem.find(
                      "models",
                      fs::TraversalMode::Recursive,
                      [](const auto& path, const auto& pathInfo) {
                        return pathInfo(path) == fs::PathInfo::File
                               && isSourceModelPath(path);
                      },
                      stopToken)
                    | kdl::and_then(
                      [&](auto paths) -> Result<std::vector<std::filesystem::path>> {
                        if (stopToken.stop_requested())
                        {
                          return Error{"Source model catalogue cancelled"};
                        }
                        auto visible = std::vector<std::filesystem::path>{};
                        visible.reserve(paths.size());
                        for (auto& path : paths)
                        {
                          if (stopToken.stop_requested())
                          {
                            return Error{"Source model catalogue cancelled"};
                          }
                          if (hasCatalogueGeometry(fileSystem, path))
                          {
                            visible.push_back(std::move(path));
                          }
                        }
                        paths = std::move(visible);
                        std::ranges::sort(paths);
                        if (stopToken.stop_requested())
                        {
                          return Error{"Source model catalogue cancelled"};
                        }
                        return paths;
                      });
           });
}

std::vector<std::string> sourcePropClasses(const Map& map)
{
  auto result = std::vector<std::string>{};
  for (const auto& definition : map.entityDefinitionManager().definitions())
  {
    if (propClass(definition.name) && definition.pointEntityDefinition)
    {
      result.push_back(definition.name);
    }
  }
  std::ranges::sort(result);
  return result;
}
const EntityNode* selectedSourceProp(const Map& map)
{
  if (
    map.worldNode().mapFormat() != MapFormat::SourceVMF
    || map.selection().nodes.size() != 1 || !map.selection().brushFaces.empty())
  {
    return nullptr;
  }
  const auto* node = dynamic_cast<const EntityNode*>(map.selection().nodes.front());
  if (!node || node->hasChildren() || !node->entity().property("model"))
  {
    return nullptr;
  }
  if (propClass(node->entity().classname()))
  {
    return node;
  }
  // Replacing a sprite/material slot with MDL is not supported. An empty or
  // unknown non-prop slot has no proven asset kind; do not guess from its name.
  if (!isSourceModelPath(*node->entity().property("model")))
  {
    return nullptr;
  }
  // Test the existing FGD model expression nonmutatingly. Fixed studio icons
  // and unrelated string properties are not replaceable model slots.
  auto probe = node->entity();
  const auto path = std::filesystem::path{"models/__sourcebroom_model_slot__.mdl"};
  probe.addOrUpdateProperty("model", path.generic_string());
  const auto spec = probe.modelSpecification();
  return spec.is_success() && spec.value().path == path ? node : nullptr;
}
bool replaceSelectedSourcePropModel(Map& map, const std::filesystem::path& model)
{
  if (!ready(map) || !available(map, model))
  {
    return false;
  }
  const auto* prop = selectedSourceProp(map);
  if (!prop)
  {
    return false;
  }
  const auto name = model.generic_string();
  if (*prop->entity().property("model") == name)
  {
    return true;
  }
  return setEntityProperty(map, "model", name);
}
Result<SourcePropAppearanceOptions> sourcePropAppearanceOptions(
  const Map& map, const std::filesystem::path& model)
{
  if (!available(map, model))
  {
    return Error{"A mounted classic Source model is required"};
  }
  return sourcePropAppearanceOptions(map.entityModelManager(), model);
}
Result<SourcePropAppearanceOptions> sourcePropAppearanceOptions(
  const EntityModelManager& manager, const std::filesystem::path& model)
{
  const auto* resource = manager.model(model);
  const auto* data = resource ? resource->data() : nullptr;
  if (!data || data->bodyParts().empty() || data->surfaces().empty())
  {
    return Error{"Supported model dependencies are still loading or unavailable"};
  }
  auto result = SourcePropAppearanceOptions{std::numeric_limits<size_t>::max(), {}};
  for (const auto& surface : data->surfaces())
  {
    result.skins = std::min(result.skins, surface.skinCount());
  }
  if (!result.skins)
  {
    return Error{"Model has no supported skin families"};
  }
  for (const auto& part : data->bodyParts())
  {
    result.bodyParts.push_back(
      {part.base, part.models.size(), part.name, part.modelNames});
  }
  return result;
}
bool setSelectedSourcePropAppearance(
  Map& map,
  const std::filesystem::path& expectedModel,
  const SourcePropAppearance appearance)
{
  const auto* prop = selectedSourceProp(map);
  const auto* current = prop ? prop->entity().property("model") : nullptr;
  if (
    !ready(map) || !current
    || !kdl::ci::str_is_equal(
      std::filesystem::path{*current}.generic_string(), expectedModel.generic_string())
    || !validAppearance(map, expectedModel, appearance))
  {
    return false;
  }
  if (
    appearanceValue(prop->entity(), "skin", appearance.skin)
    && appearanceValue(prop->entity(), "body", appearance.body))
  {
    return true;
  }
  auto transaction = Transaction{map, "Set Source Prop Appearance"};
  if (!writeAppearance(map, *prop, appearance))
  {
    transaction.cancel();
    return false;
  }
  return transaction.commit();
}
Result<vm::bbox3d> sourcePropPlacementBounds(
  const Map& map,
  const std::string& classname,
  const std::filesystem::path& model,
  const bool useModelBounds,
  const uint32_t body,
  const double yaw)
{
  if (!validYaw(yaw))
  {
    return Error{"Placement yaw must be finite and within [-360, 360] degrees"};
  }
  const auto angle = normalizedYaw(yaw);
  const auto rotation = sourcePropPlacementRotation(angle);
  const auto rotate = [&](const vm::bbox3d& bounds) {
    return angle == 0.0 ? bounds : bounds.transform(rotation);
  };
  const auto* definition = map.entityDefinitionManager().definition(classname);
  if (
    !ready(map) || !definition || !definition->pointEntityDefinition
    || !propClass(classname))
  {
    return Error{"Placement requires an editable native map and explicit FGD prop class"};
  }
  if (!useModelBounds)
  {
    const auto originalBounds = definition->pointEntityDefinition->bounds;
    for (size_t axis = 0; axis < 3; ++axis)
    {
      if (
        !std::isfinite(originalBounds.min[axis])
        || !std::isfinite(originalBounds.max[axis])
        || originalBounds.min[axis] > originalBounds.max[axis])
      {
        return Error{"FGD bounds must be finite and ordered"};
      }
    }
    const auto bounds = rotate(originalBounds);
    if (angle != 0.0 && !map.worldBounds().contains(bounds))
    {
      return Error{"Rotated FGD bounds are outside the preview envelope"};
    }
    return bounds;
  }
  if (
    !sourcePropAppearanceOptions(map, model).is_success()
    || body > uint32_t(std::numeric_limits<int32_t>::max()))
  {
    return Error{"Supported selected model preview data is required for model bounds"};
  }
  const auto* resource = map.entityModelManager().model(model);
  const auto* data = resource ? resource->data() : nullptr;
  const auto* frame = data ? data->frame(0, body) : nullptr;
  if (!frame)
  {
    return Error{"Selected model preview frame is unavailable"};
  }
  const auto bounds = vm::bbox3d{frame->bounds()};
  auto positiveAxes = 0;
  for (size_t axis = 0; axis < 3; ++axis)
  {
    if (
      !std::isfinite(bounds.min[axis]) || !std::isfinite(bounds.max[axis])
      || bounds.min[axis] > bounds.max[axis])
    {
      return Error{"Model preview bounds must be finite and ordered"};
    }
    positiveAxes += bounds.max[axis] > bounds.min[axis] ? 1 : 0;
  }
  if (positiveAxes < 2 || !map.worldBounds().contains(bounds))
  {
    return Error{"Model preview bounds are degenerate or outside the preview envelope"};
  }
  const auto rotatedBounds = rotate(bounds);
  if (!map.worldBounds().contains(rotatedBounds))
  {
    return Error{"Rotated model bounds are outside the preview envelope"};
  }
  return rotatedBounds;
}
Result<vm::bbox3d> sourcePropGroundPlacementBounds(
  const Map& map,
  const std::string& classname,
  const std::filesystem::path& model,
  const bool useModelBounds,
  const uint32_t body,
  const double yaw)
{
  const auto original =
    sourcePropPlacementBounds(map, classname, model, useModelBounds, body, 0.0);
  if (original.is_error())
  {
    return original;
  }
  if (
    original.value().min.x() >= original.value().max.x()
    || original.value().min.y() >= original.value().max.y())
  {
    return Error{"Ground support requires positive original local XY bounds"};
  }
  return sourcePropPlacementBounds(map, classname, model, useModelBounds, body, yaw);
}
std::optional<vm::vec3d> sourcePropGroundPosition(
  const vm::bbox3d& bounds,
  const vm::bbox3d& worldBounds,
  const vm::ray3d& ray,
  const vm::vec3d& normal,
  const std::vector<vm::vec3d>& polygon,
  const double distance)
{
  constexpr auto epsilon = 1e-7;
  const auto finite = [](const vm::vec3d& v) {
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
  };
  const auto ordered = [&](const vm::bbox3d& b) {
    return finite(b.min) && finite(b.max) && b.min.x() <= b.max.x()
           && b.min.y() <= b.max.y() && b.min.z() <= b.max.z();
  };
  if (
    !ordered(bounds) || !ordered(worldBounds) || bounds.min.x() >= bounds.max.x()
    || bounds.min.y() >= bounds.max.y() || !finite(ray.origin) || !finite(ray.direction)
    || !std::isfinite(vm::dot(ray.direction, ray.direction))
    || vm::dot(ray.direction, ray.direction) <= 0 || ray.direction.z() >= 0
    || !finite(normal) || std::abs(normal.x()) > epsilon || std::abs(normal.y()) > epsilon
    || std::abs(normal.z() - 1) > epsilon || !std::isfinite(distance) || distance < 0
    || polygon.size() < 3)
    return std::nullopt;
  const auto hit = vm::point_at_distance(ray, distance);
  if (!finite(hit))
    return std::nullopt;
  const auto height = polygon.front().z();
  for (const auto& v : polygon)
    if (!finite(v) || std::abs(v.z() - height) > epsilon)
      return std::nullopt;
  if (std::abs(hit.z() - height) > epsilon)
    return std::nullopt;
  const auto cross = [](const vm::vec3d& a, const vm::vec3d& b) {
    return a.x() * b.y() - a.y() * b.x();
  };
  auto area = 0.0;
  for (size_t i = 0; i < polygon.size(); ++i)
    area += cross(
      polygon[i] - polygon.front(), polygon[(i + 1) % polygon.size()] - polygon.front());
  if (!std::isfinite(area) || area == 0)
    return std::nullopt;
  const auto inside = [&](const vm::vec3d& p) {
    for (size_t i = 0; i < polygon.size(); ++i)
    {
      const auto edge = polygon[(i + 1) % polygon.size()] - polygon[i];
      const auto length = std::hypot(edge.x(), edge.y());
      if (!std::isfinite(length) || length == 0)
        return false;
      const auto side = cross(edge, p - polygon[i]) * (area > 0 ? 1 : -1);
      if (!std::isfinite(side) || side < -epsilon * length)
        return false;
    }
    return true;
  };
  // Also establish a nondegenerate convex ring, not merely an area sum.
  for (const auto& v : polygon)
    if (!inside(v))
      return std::nullopt;
  const auto position = vm::vec3d{
    hit.x() - bounds.center().x(),
    hit.y() - bounds.center().y(),
    height - bounds.min.z()};
  const auto min = bounds.min + position;
  const auto max = bounds.max + position;
  if (!finite(position) || !finite(min) || !finite(max))
    return std::nullopt;
  for (size_t axis = 0; axis < 3; ++axis)
    if (min[axis] < worldBounds.min[axis] || max[axis] > worldBounds.max[axis])
      return std::nullopt;
  for (const auto x : {min.x(), max.x()})
    for (const auto y : {min.y(), max.y()})
      if (!inside(vm::vec3d{x, y, height}))
        return std::nullopt;
  return position;
}

namespace
{
bool completeGroundMetadata(
  const VmfDocument& document, const VmfEntryId side, const size_t size)
{
  // Created meshes have no original dispinfo. The Scene support observer proves
  // their registered private canonical origin; no mutable metadata setter exists.
  auto found = false;
  for (const auto block : document.entries().at(side).children)
  {
    if (document.decodedKey(block) != "dispinfo")
      continue;
    if (found || !document.entries()[block].isBlock())
      return false;
    found = true;
    auto tags = false;
    for (const auto field : document.entries()[block].children)
    {
      const auto name = document.decodedKey(field);
      const auto& entry = document.entries()[field];
      if (name == "flags" || name == "subdiv")
      {
        if (!entry.value || document.tokenContents(*entry.value) != "0")
          return false;
      }
      if (
        name == "normals" || name == "distances" || name == "alphas" || name == "offsets"
        || name == "offset_normals")
      {
        // The Scene support observer checks numeric counts and unique row names;
        // missing rows must not turn parser defaults into an inferred surface.
        if (!entry.isBlock() || entry.children.size() != size)
          return false;
      }
      if (name != "triangle_tags" && name != "allowed_verts")
        continue;
      if (!entry.isBlock())
        return false;
      if (name == "triangle_tags")
      {
        if (tags || entry.children.size() != size - 1)
          return false;
        tags = true;
      }
      else if (entry.children.size() != 1)
        return false;
      auto rows = std::vector<bool>(size - 1, false);
      for (const auto row : entry.children)
      {
        const auto& value = document.entries()[row].value;
        if (!value)
          return false;
        const auto key = document.decodedKey(row);
        size_t count = 0;
        if (name == "triangle_tags")
        {
          if (!key.starts_with("row"))
            return false;
          size_t index = 0;
          const auto suffix = key.substr(3);
          const auto parsed =
            std::from_chars(suffix.data(), suffix.data() + suffix.size(), index);
          if (
            parsed.ec != std::errc{} || parsed.ptr != suffix.data() + suffix.size()
            || index >= rows.size() || rows[index])
            return false;
          rows[index] = true;
          count = 2 * (size - 1);
        }
        else
        {
          if (key != "10")
            return false;
          count = 10;
        }
        auto text = document.tokenContents(*value);
        for (size_t i = 0; i < count; ++i)
        {
          const auto begin = text.find_first_not_of(" \t\r\n");
          if (begin == std::string_view::npos)
            return false;
          text.remove_prefix(begin);
          const auto end = text.find_first_of(" \t\r\n");
          const auto token = text.substr(0, end);
          // Only the known complete-surface subset. Unknown bits, removal tags
          // and constrained allowed-vertex masks are not inferred to be solid.
          if (token != (name == "triangle_tags" ? "0" : "-1"))
            return false;
          text.remove_prefix(end == std::string_view::npos ? text.size() : end);
        }
        if (text.find_first_not_of(" \t\r\n") != std::string_view::npos)
          return false;
      }
    }
    if (!tags)
      return false;
  }
  return true;
}
} // namespace

std::optional<vm::vec3d> sourcePropHeightfieldGroundPosition(
  const vm::bbox3d& bounds,
  const vm::bbox3d& worldBounds,
  const vm::ray3d& ray,
  const SourceDisplacement& mesh,
  const double distance)
{
  const auto finite = [](const vm::vec3d& v) {
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
  };
  const auto ordered = [&](const vm::bbox3d& b) {
    return finite(b.min) && finite(b.max) && b.min.x() <= b.max.x()
           && b.min.y() <= b.max.y() && b.min.z() <= b.max.z();
  };
  if (
    !ordered(bounds) || !ordered(worldBounds) || bounds.min.x() >= bounds.max.x()
    || bounds.min.y() >= bounds.max.y() || !finite(ray.origin) || !finite(ray.direction)
    || ray.direction.z() >= 0 || !std::isfinite(vm::dot(ray.direction, ray.direction))
    || !std::isfinite(distance) || distance < 0 || mesh.power() < 2 || mesh.power() > 4
    || !mesh.canEditDistances()
    || (!mesh.canEditOffsets() && !mesh.canInitializeOffsets())
    || (!mesh.canEditAlphas() && !mesh.canInitializeAlphas()))
    return std::nullopt;
  const auto size = (size_t{1} << mesh.power()) + 1;
  const auto& base = mesh.basePositions();
  const auto& points = mesh.positions();
  const auto& indices = mesh.indices();
  if (
    mesh.size() != size || base.size() != size * size || points.size() != base.size()
    || indices.size() != 6 * (size - 1) * (size - 1))
    return std::nullopt;
  const auto u = base[size - 1] - base[0];
  const auto v = base[size * (size - 1)] - base[0];
  // Initial subset is rectangular, not general skewed/parallelogram terrain.
  // Exact XY correspondence deliberately refuses even tiny lateral deformation.
  if (
    base.back() != base[0] + u + v || !finite(u) || !finite(v) || u.z() != 0 || v.z() != 0
    || !(
      (u.x() != 0 && u.y() == 0 && v.x() == 0 && v.y() != 0)
      || (u.y() != 0 && u.x() == 0 && v.y() == 0 && v.x() != 0)))
    return std::nullopt;
  const auto area = u.x() * v.y() - u.y() * v.x();
  const auto scale = std::max(
    {1.0,
     std::abs(base[0].x()),
     std::abs(base[0].y()),
     std::abs(u.x()),
     std::abs(u.y()),
     std::abs(v.x()),
     std::abs(v.y())});
  const auto resolution = std::sqrt(std::numeric_limits<double>::epsilon()) * scale;
  const auto step =
    std::min(std::hypot(u.x(), u.y()), std::hypot(v.x(), v.y())) / double(size - 1);
  if (!std::isfinite(area) || area <= 0 || step <= resolution)
    return std::nullopt;
  for (size_t y = 0; y < size; ++y)
    for (size_t x = 0; x < size; ++x)
    {
      const auto i = y * size + x;
      const auto a = base[0] * (1 - double(x) / double(size - 1))
                     + base[size - 1] * (double(x) / double(size - 1));
      const auto b = base[size * (size - 1)] * (1 - double(x) / double(size - 1))
                     + base.back() * (double(x) / double(size - 1));
      const auto expected =
        a * (1 - double(y) / double(size - 1)) + b * (double(y) / double(size - 1));
      if (
        !finite(base[i]) || !finite(points[i]) || base[i] != expected
        || std::abs(base[i].z() - base[0].z())
             > 32 * std::numeric_limits<double>::epsilon()
                 * std::max(1.0, std::abs(base[0].z()))
        || points[i].x() != base[i].x() || points[i].y() != base[i].y()
        || !worldBounds.contains(points[i]))
        return std::nullopt;
    }
  for (size_t y = 0; y + 1 < size; ++y)
    for (size_t x = 0; x + 1 < size; ++x)
    {
      const auto tl = uint32_t(y * size + x), tr = tl + 1;
      const auto bl = tl + uint32_t(size), br = bl + 1;
      const auto expected = (x + y) % 2 ? std::array{tl, bl, tr, tr, bl, br}
                                        : std::array{tl, bl, br, tl, br, tr};
      const auto begin = 6 * (y * (size - 1) + x);
      if (!std::equal(expected.begin(), expected.end(), indices.begin() + begin))
        return std::nullopt;
    }
  const auto hit = vm::point_at_distance(ray, distance);
  if (!finite(hit))
    return std::nullopt;
  auto position =
    vm::vec3d{hit.x() - bounds.center().x(), hit.y() - bounds.center().y(), 0};
  const auto min = bounds.min + position, max = bounds.max + position;
  const auto domain = *vm::bbox3d::build(base);
  // No outward epsilon: an uncovered sliver must refuse, not become a gap.
  if (
    !finite(min) || !finite(max) || min.x() < domain.min.x() || max.x() > domain.max.x()
    || min.y() < domain.min.y() || max.y() > domain.max.y())
    return std::nullopt;
  // XYZ plus a nonnegative Z roundoff envelope. Original mesh vertices remain
  // exact, so an interior native peak is not lifted by unrelated edge clipping.
  using Point = std::array<long double, 4>;
  auto height = -std::numeric_limits<long double>::infinity();
  for (size_t i = 0; i < indices.size(); i += 3)
  {
    auto polygon = std::vector<Point>{};
    auto zscale = 1.0L;
    for (size_t j = 0; j < 3; ++j)
    {
      const auto& p = points[indices[i + j]];
      polygon.push_back({p.x(), p.y(), p.z(), 0});
      zscale = std::max(zscale, std::abs(static_cast<long double>(p.z())));
    }
    // Production triangles use -cross. Complete canonical indices and the
    // positive lattice determinant prove every projected triangle faces upward.
    const auto varying = polygon[0][2] != polygon[1][2] || polygon[0][2] != polygon[2][2];
    for (size_t plane = 0; plane < 4 && !polygon.empty(); ++plane)
    {
      const auto axis = plane / 2;
      const auto lower = plane % 2 == 0;
      const auto boundary = static_cast<long double>(lower ? min[axis] : max[axis]);
      auto clipped = std::vector<Point>{};
      auto a = polygon.back();
      auto ain = lower ? a[axis] >= boundary : a[axis] <= boundary;
      for (const auto& b : polygon)
      {
        const auto bin = lower ? b[axis] >= boundary : b[axis] <= boundary;
        if (ain != bin)
        {
          const auto t = (boundary - a[axis]) / (b[axis] - a[axis]);
          if (
            !std::isfinite(t) || t < 0 || t > 1 || (t == 0 && boundary != a[axis])
            || (t == 1 && boundary != b[axis]))
            return std::nullopt;
          auto p = t == 0 ? a : b;
          if (t != 0 && t != 1)
          {
            for (size_t k = 0; k < 3; ++k)
              p[k] = a[k] * (1 - t) + b[k] * t;
            // MSVC long double may equal double. Bound each interpolation
            // upward, including conditioning by world XY / lattice spacing.
            p[3] = varying ? std::max(a[3], b[3])
                               + 256 * std::numeric_limits<long double>::epsilon()
                                   * zscale * (1 + static_cast<long double>(scale) / step)
                           : 0;
            if (!varying)
              p[2] = a[2];
          }
          p[axis] = boundary;
          if (!std::ranges::all_of(
                p, [](const auto value) { return std::isfinite(value); }))
            return std::nullopt;
          clipped.push_back(p);
        }
        if (bin)
          clipped.push_back(b);
        a = b;
        ain = bin;
      }
      polygon = std::move(clipped);
    }
    for (const auto& p : polygon)
      height = std::max(height, p[2] + p[3]);
  }
  if (!std::isfinite(height))
    return std::nullopt;
  auto contact = static_cast<double>(height);
  if (static_cast<long double>(contact) < height)
    contact = std::nextafter(contact, std::numeric_limits<double>::infinity());
  auto z = contact - bounds.min.z();
  if (static_cast<long double>(z) + bounds.min.z() < height)
    z = std::nextafter(z, std::numeric_limits<double>::infinity());
  // Extremely asymmetric bounds can lose the contact on translated addition.
  // Refuse rather than silently leave the rendered envelope under the surface.
  if (static_cast<long double>(bounds.min.z() + z) < height)
    return std::nullopt;
  position[2] = z;
  if (!finite(position))
    return std::nullopt;
  const auto placedMin = bounds.min + position, placedMax = bounds.max + position;
  if (
    !finite(placedMin) || !finite(placedMax) || !worldBounds.contains(placedMin)
    || !worldBounds.contains(placedMax))
    return std::nullopt;
  return position;
}

namespace
{
std::optional<vm::vec3d> sourcePropWorldZGroundPosition(
  const vm::bbox3d& bounds,
  const vm::bbox3d& worldBounds,
  const vm::ray3d& ray,
  const SourceDisplacement& mesh,
  const double distance)
{
  namespace geometry = source_prop_ground_geometry;
  if (
    mesh.power() < 2 || mesh.power() > 4 || !mesh.canEditDistances()
    || (!mesh.canEditOffsets() && !mesh.canInitializeOffsets())
    || (!mesh.canEditAlphas() && !mesh.canInitializeAlphas()) || !std::isfinite(distance)
    || distance < 0 || ray.direction.z() >= 0)
    return std::nullopt;
  const auto size = (size_t{1} << mesh.power()) + 1;
  const auto count = size * size;
  if (
    mesh.size() != size || mesh.basePositions().size() != count
    || mesh.positions().size() != count)
    return std::nullopt;
  auto base = std::array<geometry::Point3, 289>{};
  auto points = std::array<geometry::Point3, 289>{};
  const auto point = [](const vm::vec3d& p) {
    return geometry::Point3{p.x(), p.y(), p.z()};
  };
  for (size_t i = 0; i < count; ++i)
  {
    base[i] = point(mesh.basePositions()[i]);
    points[i] = point(mesh.positions()[i]);
  }
  // Raw actual native hit XY and current enclosing local bounds, never a base ray.
  const auto hit = vm::point_at_distance(ray, distance);
  auto origin =
    vm::vec3d{hit.x() - bounds.center().x(), hit.y() - bounds.center().y(), 0};
  const auto min = bounds.min + origin, max = bounds.max + origin;
  const auto result = geometry::contact(
    geometry::Query{
      static_cast<unsigned int>(mesh.power()),
      std::span<const geometry::Point3>{base.data(), count},
      std::span<const geometry::Point3>{points.data(), count},
      mesh.indices(),
      origin.x(),
      origin.y(),
      {point(bounds.min), point(bounds.max)},
      {min.x(), max.x(), min.y(), max.y()},
      {point(worldBounds.min), point(worldBounds.max)}});
  if (!result)
    return std::nullopt;
  origin[2] = result->originZ;
  return worldBounds.contains(origin) ? std::optional{origin} : std::nullopt;
}
} // namespace

std::optional<SourcePropGroundSupport> sourcePropGroundSupport(
  Map& map, const vm::ray3d& ray, const vm::bbox3d& bounds)
{
  if (!ready(map) || !map.vmfScene())
    return std::nullopt;
  for (size_t axis = 0; axis < 3; ++axis)
    if (!std::isfinite(ray.origin[axis]) || !std::isfinite(ray.direction[axis]))
      return std::nullopt;
  if (
    !std::isfinite(vm::dot(ray.direction, ray.direction))
    || vm::dot(ray.direction, ray.direction) <= 0)
    return std::nullopt;
  auto picks = PickResult::byDistance();
  pick(map, ray, picks);
  // Nearest actual hit is authoritative; never search through an obstruction.
  const auto& hit = picks.first(HitFilters::any());
  const auto handle = hitToFaceHandle(hit);
  if (!handle)
    return std::nullopt;
  const auto& node = handle->node();
  const auto& face = handle->face();
  const auto member = map.vmfScene()->registeredVisgroupMember(node);
  const auto side = map.vmfScene()->registeredBrushFaceEntry(node, handle->faceIndex());
  if (
    !member || !map.editorContext().visible(node, face)
    || !map.editorContext().editable(node, face))
    return std::nullopt;
  const auto polygon = face.vertexPositions();
  const auto normal = face.boundary().normal;
  if (const auto& mesh = face.sourceDisplacement())
  {
    try
    {
      if (
        node.parent() != map.worldNode().defaultLayer() || mesh->power() < 2
        || mesh->power() > 4 || polygon.size() != 4 || normal != vm::vec3d{0, 0, 1})
        return std::nullopt;
      const auto legacyAuthority =
        map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
          node, handle->faceIndex())
        || (side
            && (map.vmfScene()->hasUnchangedOriginalBrushBase(node)
                || map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
                  node, handle->faceIndex()))
            && map.vmfScene()->hasKnownOriginalDisplacementSurface(
              node, handle->faceIndex())
            && completeGroundMetadata(map.vmfScene()->document(), *side, mesh->size()));
      auto position = std::optional<vm::vec3d>{};
      if (legacyAuthority)
      {
        map.vmfScene()->validateContents(
          node, NodeContents{node.brush()}, map.worldBounds());
        position = sourcePropHeightfieldGroundPosition(
          bounds, map.worldBounds(), ray, *mesh, hit.distance());
      }
      if (!position)
      {
        // New permission is explicit and separate; binding is never a document row.
        const auto orientedAuthority =
          map.vmfScene()->registeredWorldZCreatedDisplacementGroundBinding(
            node, handle->faceIndex())
          || (map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(
                node, handle->faceIndex())
              && side
              && map.vmfScene()->hasKnownOriginalDisplacementSurface(
                node, handle->faceIndex())
              && completeGroundMetadata(map.vmfScene()->document(), *side, mesh->size()));
        // Loaded originals may have a convex horizontal non-axis baseline.
        // Keep their full original-only proof separate from private creation.
        const auto knownLoadedOriginalAuthority =
          side
          && map.vmfScene()->hasKnownOriginalDisplacementSurface(
            node, handle->faceIndex())
          && map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
            node, handle->faceIndex())
          && completeGroundMetadata(map.vmfScene()->document(), *side, mesh->size());
        if (!orientedAuthority && !knownLoadedOriginalAuthority)
          return std::nullopt;
        map.vmfScene()->validateContents(
          node, NodeContents{node.brush()}, map.worldBounds());
        position = sourcePropWorldZGroundPosition(
          bounds, map.worldBounds(), ray, *mesh, hit.distance());
        if (!position)
          return std::nullopt;
      }
      return SourcePropGroundSupport{
        *member,
        face.lineNumber(),
        ray.origin,
        ray.direction,
        normal,
        polygon,
        hit.distance(),
        *position,
        SourcePropGroundSurface::Heightfield,
        *mesh};
    }
    catch (const std::exception&)
    {
      return std::nullopt;
    }
  }
  if (
    const auto binding =
      map.vmfScene()->knownDrawnFlatGroundBinding(node, handle->faceIndex()))
  {
    try
    {
      map.vmfScene()->validateContents(
        node, NodeContents{node.brush()}, map.worldBounds());
      const auto position = sourcePropGroundPosition(
        bounds, map.worldBounds(), ray, normal, polygon, hit.distance());
      if (!position)
        return std::nullopt;
      return SourcePropGroundSupport{
        *member,
        *binding,
        ray.origin,
        ray.direction,
        normal,
        polygon,
        hit.distance(),
        *position};
    }
    catch (const std::exception&)
    {
      return std::nullopt;
    }
  }
  if (!side)
    return std::nullopt;
  const auto position = sourcePropGroundPosition(
    bounds, map.worldBounds(), ray, normal, polygon, hit.distance());
  if (!position)
    return std::nullopt;
  return SourcePropGroundSupport{
    *member,
    face.lineNumber(),
    ray.origin,
    ray.direction,
    normal,
    polygon,
    hit.distance(),
    *position};
}

EntityNode* placeSourceProp(
  Map& map,
  const std::string& classname,
  const std::filesystem::path& model,
  const vm::vec3d& position,
  const std::optional<SourcePropAppearance> appearance,
  const std::optional<double> yaw,
  const SourcePropPlacementOrigin originMode)
{
  if ((originMode != SourcePropPlacementOrigin::LegacyTranslated
       && originMode != SourcePropPlacementOrigin::ExactAbsolute)
      || (yaw && !validYaw(*yaw)) || !ready(map) || !available(map, model)
      || (appearance && !validAppearance(map, model, *appearance))
      || (!std::isfinite(position.x()) || !std::isfinite(position.y()) || !std::isfinite(position.z()))
      || !map.worldBounds().contains(position))
  {
    return nullptr;
  }
  const auto* definition = map.entityDefinitionManager().definition(classname);
  if (!definition || !definition->pointEntityDefinition || !propClass(classname))
  {
    return nullptr;
  }
  auto transaction = Transaction{map, "Place Source Prop"};
  const auto exactOrigin = originMode == SourcePropPlacementOrigin::ExactAbsolute;
  auto* node =
    createPointEntity(map, *definition, exactOrigin ? vm::vec3d{0, 0, 0} : position);
  if (
    !node || !setEntityProperty(map, "model", model.generic_string())
    || (appearance && !writeAppearance(map, *node, *appearance))
    || (yaw && !writeYaw(map, *node, *yaw))
    || (exactOrigin && (!writeAbsoluteOrigin(map, position) || node->entity().origin() != position)))
  {
    transaction.cancel();
    return nullptr;
  }
  if (!transaction.commit())
  {
    return nullptr;
  }
  return node;
}
} // namespace tb::mdl
