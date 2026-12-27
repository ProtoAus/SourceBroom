/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/Map_SourceOverlays.h"

#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/EditorContext.h"
#include "mdl/Entity.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityNode.h"
#include "mdl/EntityProperties.h"
#include "mdl/Map.h"
#include "mdl/Map_Nodes.h"
#include "mdl/ModelUtils.h"
#include "mdl/NodeQueries.h"
#include "mdl/Selection.h"
#include "mdl/SourceDecal.h"
#include "mdl/SourceOverlay.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/overload.h"
#include "kd/ranges/contains.h"

#include "vm/mat_ext.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <unordered_map>
#include <variant>

namespace tb::mdl
{
namespace
{
constexpr auto MaterialKey = "material";
constexpr auto PlaceholderSize = 64.0;

using MovedBrushes = std::unordered_map<const Node*, const Brush*>;

// Compilers do not put overlays on the brushes of other entities.
bool takesOverlays(const BrushNode& brushNode)
{
  const auto* entityNode = brushNode.entity();
  return entityNode
         && (isWorldspawn(entityNode->entity().classname()) || entityNode->entity().classname() == "func_detail");
}

/** The sides near an overlay. The brushes in moved count as being where they will be. */
std::vector<SourceOverlaySurface> surfacesNear(
  const Map& map, const SourceOverlay& overlay, const MovedBrushes& moved = {})
{
  const auto& scene = *map.vmfScene();
  const auto bounds = overlay.bounds().expand(SourceOverlayReach);

  auto result = std::vector<SourceOverlaySurface>{};
  const auto add = [&](const BrushNode& brushNode, const Brush& brush) {
    if (takesOverlays(brushNode) && map.editorContext().visible(brushNode))
    {
      for (const auto& face : brush.faces())
      {
        result.push_back({&brush, &face, scene.nativeSideId(face)});
      }
    }
  };

  for (const auto* node : map.worldNode().nodeTree().find_intersectors(bounds))
  {
    const auto* brushNode = dynamic_cast<const BrushNode*>(node);
    if (brushNode && !moved.contains(brushNode))
    {
      add(*brushNode, brushNode->brush());
    }
  }
  for (const auto& [node, brush] : moved)
  {
    if (brush->bounds().intersects(bounds))
    {
      add(static_cast<const BrushNode&>(*node), *brush);
    }
  }
  return result;
}

const SourceOverlaySurface* findSide(
  const std::vector<SourceOverlaySurface>& surfaces, const std::string& side)
{
  const auto it = std::ranges::find(surfaces, side, &SourceOverlaySurface::side);
  return it != surfaces.end() ? &*it : nullptr;
}

std::vector<std::string> touchedSides(
  const SourceOverlay& overlay, const std::vector<SourceOverlaySurface>& surfaces)
{
  auto result = std::vector<std::string>{};
  std::ranges::copy_if(overlay.sides, std::back_inserter(result), [&](const auto& side) {
    const auto* surface = findSide(surfaces, side);
    return surface
           && !sourceOverlayPolygons(overlay, *surface->brush, *surface->face).empty();
  });
  return result;
}

/**
 * Moves an overlay back onto a surface that it was moved along. On a slope it keeps the
 * coordinates that the user chose, and only the others follow the surface.
 */
SourceOverlay slideOnto(
  SourceOverlay overlay, const SourceOverlaySurface& surface, const vm::vec3d& delta)
{
  constexpr auto SteepestSlope = 0.1;

  const auto& plane = surface.face->boundary();
  auto axis = std::optional<size_t>{};
  for (const auto i : {size_t{2}, size_t{0}, size_t{1}})
  {
    if (
      std::abs(delta[i]) < 0.001 && std::abs(plane.normal[i]) > SteepestSlope
      && (!axis || std::abs(plane.normal[i]) > std::abs(plane.normal[*axis]) + 0.001))
    {
      axis = i;
    }
  }
  if (axis)
  {
    auto position = overlay.origin;
    position[*axis] -= plane.point_distance(position) / plane.normal[*axis];
    if (vm::distance(position, overlay.origin) < SourceOverlayReach)
    {
      overlay.origin = position;
    }
  }
  return overlay;
}

/**
 * Puts an overlay onto the closest surface. Sides that it was on and still touches stay,
 * also around corners. With cover, it gets every other side of that surface as well.
 */
SourceOverlay attach(
  SourceOverlay overlay,
  const std::vector<SourceOverlaySurface>& surfaces,
  const bool cover,
  const vm::vec3d& delta = {})
{
  const auto* surface = findSourceOverlaySurface(overlay, surfaces);
  if (!surface)
  {
    overlay.sides.clear();
    return overlay;
  }
  if (!vm::is_zero(delta, 0.001))
  {
    auto moved = slideOnto(overlay, *surface, delta);
    if (findSourceOverlaySurface(moved, surfaces) == surface)
    {
      overlay = std::move(moved);
    }
  }
  overlay = alignSourceOverlay(std::move(overlay), *surface->face);
  auto sides = touchedSides(overlay, surfaces);
  if (cover || sides.empty())
  {
    for (auto& side : coveredSourceOverlaySides(overlay, *surface, surfaces))
    {
      if (!kdl::ranges::contains(sides, side))
      {
        sides.push_back(std::move(side));
      }
    }
  }
  overlay.sides = std::move(sides);
  return overlay;
}

/** Whether an overlay is on all of the surface, rather than on sides picked by hand. */
bool coversSurface(const Map& map, const SourceOverlay& overlay)
{
  const auto surfaces = surfacesNear(map, overlay);
  const auto* surface = findSourceOverlaySurface(overlay, surfaces);
  return !surface
         || std::ranges::all_of(
           coveredSourceOverlaySides(overlay, *surface, surfaces),
           [&](const auto& side) { return kdl::ranges::contains(overlay.sides, side); });
}

bool editSelectedOverlays(
  Map& map,
  const std::string& commandName,
  const std::function<void(Entity&, SourceOverlay&)>& edit)
{
  auto nodesToSwap = std::vector<std::pair<Node*, NodeContents>>{};
  for (auto* entityNode : map.selection().entities)
  {
    auto entity = entityNode->entity();
    const auto before = readSourceOverlay(entity);
    if (before)
    {
      auto after = *before;
      edit(entity, after);
      writeSourceOverlay(entity, after);
      if (entity != entityNode->entity())
      {
        nodesToSwap.emplace_back(entityNode, NodeContents{std::move(entity)});
      }
    }
  }
  return nodesToSwap.empty()
         || updateNodeContents(
           map,
           commandName,
           std::move(nodesToSwap),
           collectContainingGroups(map.selection().nodes));
}

/** The overlay that was added last. */
const EntityNode* latestOverlay(const Map& map)
{
  const EntityNode* result = nullptr;
  map.worldNode().accept(
    kdl::overload(
      [](auto&& thisLambda, const WorldNode& node) { node.visitChildren(thisLambda); },
      [](auto&& thisLambda, const LayerNode& node) { node.visitChildren(thisLambda); },
      [](auto&& thisLambda, const GroupNode& node) { node.visitChildren(thisLambda); },
      [&](const EntityNode& node) {
        const auto* material =
          isSourceOverlay(node.entity()) ? node.entity().property(MaterialKey) : nullptr;
        if (
          material && !material->empty()
          && (!result || node.lineNumber() > result->lineNumber()))
        {
          result = &node;
        }
      },
      [](const BrushNode&) {},
      [](const PatchNode&) {}));
  return result;
}

vm::mat4x4d mirrorAlong(const vm::vec3d& n)
{
  // clang-format off
  return {
    1 - 2 * n.x() * n.x(),    -2 * n.x() * n.y(),    -2 * n.x() * n.z(), 0,
       -2 * n.y() * n.x(), 1 - 2 * n.y() * n.y(),    -2 * n.y() * n.z(), 0,
       -2 * n.z() * n.x(),    -2 * n.z() * n.y(), 1 - 2 * n.z() * n.z(), 0,
                        0,                     0,                     0, 1};
  // clang-format on
}

bool isClose(const vm::vec2d& lhs, const vm::vec2d& rhs)
{
  return vm::is_equal(lhs, rhs, 0.01);
}
} // namespace

void initSourceOverlay(const Map& map, Entity& entity, const EntityDefinition* definition)
{
  const auto* ownMaterial = entity.property(MaterialKey);
  auto material = ownMaterial ? *ownMaterial : std::string{};
  auto size = std::optional<vm::vec2d>{};
  if (
    material.empty() && isDecalMaterialName(map.currentMaterialName())
    && map.materialManager().material(map.currentMaterialName()))
  {
    material = map.currentMaterialName();
  }
  if (const auto* latest = latestOverlay(map))
  {
    const auto& latestMaterial = *latest->entity().property(MaterialKey);
    if (material.empty() || material == latestMaterial)
    {
      material = latestMaterial;
      const auto overlay = readSourceOverlay(latest->entity());
      size = overlay ? std::optional{overlay->size()} : std::nullopt;
    }
  }
  if (!size || size->x() < 1.0 || size->y() < 1.0)
  {
    size = sourceOverlayImageSize(map, material)
             .value_or(vm::vec2d{PlaceholderSize, PlaceholderSize});
  }
  entity.addOrUpdateProperty(MaterialKey, material);
  writeSourceOverlay(
    entity, makeSourceOverlay(entity.origin(), {0, 0, 1}, *size), definition);
}

void convertToSourceOverlay(const Map& map, Entity& entity)
{
  constexpr auto DecalKey = "texture";

  const auto* decal = entity.property(DecalKey);
  if (decal && !entity.hasProperty(MaterialKey))
  {
    entity.renameProperty(DecalKey, MaterialKey);
  }
  entity.addOrUpdateProperty(
    EntityPropertyKeys::Classname, std::string{SourceOverlayClassname});
  initSourceOverlay(
    map,
    entity,
    map.entityDefinitionManager().definition(std::string{SourceOverlayClassname}));
  if (const auto overlay = readSourceOverlay(entity))
  {
    writeSourceOverlay(entity, attach(*overlay, surfacesNear(map, *overlay), true));
  }
}

void transformSourceOverlays(
  const Map& map,
  const vm::mat4x4d& transformation,
  std::vector<std::pair<Node*, NodeContents>>& nodes)
{
  const auto isOverlay = [](const auto& entry) {
    const auto* entityNode = dynamic_cast<const EntityNode*>(entry.first);
    return entityNode && isSourceOverlay(entityNode->entity());
  };
  if (!map.vmfScene() || std::ranges::none_of(nodes, isOverlay))
  {
    return;
  }

  auto movedBrushes = MovedBrushes{};
  auto movedSides = std::set<std::string>{};
  for (const auto& [node, contents] : nodes)
  {
    if (const auto* brush = std::get_if<Brush>(&contents.get()))
    {
      movedBrushes.emplace(node, brush);
      for (const auto& face : brush->faces())
      {
        movedSides.insert(map.vmfScene()->nativeSideId(face));
      }
    }
  }

  for (auto& entry : nodes)
  {
    if (!isOverlay(entry))
    {
      continue;
    }
    auto entity = static_cast<const EntityNode*>(entry.first)->entity();
    const auto before = readSourceOverlay(entity);
    if (!before)
    {
      continue;
    }

    const auto movesAlong = std::ranges::any_of(
      before->sides, [&](const auto& side) { return movedSides.contains(side); });
    if (movesAlong)
    {
      if (const auto after = transformSourceOverlay(*before, transformation))
      {
        writeSourceOverlay(entity, *after);
      }
    }
    else
    {
      // Mirroring an overlay front to back turns it around. The wall is still where it
      // was, so nothing should happen to the image.
      const auto& normal = before->normal;
      const auto linear = vm::strip_translation(transformation);
      const auto turnedAround =
        vm::dot(vm::cross(linear * before->u, linear * before->v), linear * normal)
            * vm::dot(vm::cross(before->u, before->v), normal)
          < 0.0
        && vm::dot(linear * normal, normal) < -0.99 * vm::length(linear * normal);
      const auto mirror = vm::translation_matrix(before->origin) * mirrorAlong(normal)
                          * vm::translation_matrix(-before->origin);
      if (
        const auto after = transformSourceOverlay(
          *before, turnedAround ? transformation * mirror : transformation))
      {
        writeSourceOverlay(
          entity,
          attach(
            *after,
            surfacesNear(map, *after, movedBrushes),
            before->sides.empty() || coversSurface(map, *before),
            linear == vm::mat4x4d::identity() ? after->origin - before->origin
                                              : vm::vec3d{}));
      }
    }
    entry.second = NodeContents{std::move(entity)};
  }
}

bool repairSelectedSourceOverlays(Map& map)
{
  return !map.vmfScene()
         || editSelectedOverlays(map, "Attach Overlays", [&](auto&, auto& overlay) {
              const auto surfaces = surfacesNear(map, overlay);
              if (
                overlay.sides.empty()
                || touchedSides(overlay, surfaces).size() != overlay.sides.size())
              {
                overlay = attach(std::move(overlay), surfaces, true);
              }
            });
}

bool coverSurfaceWithSelectedSourceOverlays(Map& map)
{
  return map.vmfScene()
         && editSelectedOverlays(map, "Cover Surface", [&](auto&, auto& overlay) {
              const auto surfaces = surfacesNear(map, overlay);
              overlay = attach(std::move(overlay), surfaces, true);
            });
}

std::optional<vm::vec2d> sourceOverlayImageSize(
  const Map& map, const std::string& materialName)
{
  constexpr auto Largest = 512.0;
  constexpr auto Smallest = 4.0;

  const auto* material = map.materialManager().material(materialName);
  if (!material)
  {
    return std::nullopt;
  }
  material->requestLoading();
  const auto* texture = gl::getTexture(material);
  if (!texture)
  {
    return std::nullopt;
  }
  // Overlays have no size of their own. Decals say how large they are; for everything
  // else take the scale that new faces have.
  const auto* defaults =
    std::get_if<gl::SourceEmbeddedDefaults>(&texture->embeddedDefaults());
  const auto scale =
    defaults && defaults->decalScale != 1.0f ? defaults->decalScale : 0.25f;
  auto size = vm::vec2d{texture->sizef()} * double(scale);
  size = size * std::min(1.0, Largest / vm::max(size.x(), size.y()));
  return vm::max(size, vm::vec2d{Smallest, Smallest});
}

bool resetSelectedSourceOverlaySizes(Map& map)
{
  return editSelectedOverlays(
    map, "Reset Overlay Size", [&](auto& entity, auto& overlay) {
      const auto* material = entity.property(MaterialKey);
      if (
        const auto size =
          material ? sourceOverlayImageSize(map, *material) : std::nullopt)
      {
        const auto part = vm::abs(overlay.end - overlay.start);
        overlay = resizeSourceOverlay(
          std::move(overlay), part.x() > 0.0 && part.y() > 0.0 ? *size * part : *size);
      }
    });
}

bool setSourceOverlayMaterial(
  Map& map, const std::string& key, const std::string& materialName)
{
  return editSelectedOverlays(map, "Set Overlay Material", [&](auto& entity, auto& overlay) {
    const auto* before = entity.property(key);
    const auto oldSize = before ? sourceOverlayImageSize(map, *before) : std::nullopt;
    const auto newSize = sourceOverlayImageSize(map, materialName);
    const auto size = overlay.size();
    if (
      newSize
      && (!before || before->empty() || (oldSize && isClose(size, *oldSize)) || isClose(size, {PlaceholderSize, PlaceholderSize})))
    {
      overlay = resizeSourceOverlay(std::move(overlay), *newSize);
    }
    entity.addOrUpdateProperty(key, materialName);
  });
}
} // namespace tb::mdl
