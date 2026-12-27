/*
 Copyright (C) 2010 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "render/EntityRenderer.h"

#include "gl/Camera.h"
#include "gl/PrimType.h"
#include "gl/VertexType.h"
#include "mdl/Brush.h"
#include "mdl/BrushNode.h"
#include "mdl/EditorContext.h"
#include "mdl/Entity.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EntityNode.h"
#include "mdl/EntityNodeBase.h"
#include "mdl/MapFormat.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/SourceOverlay.h"
#include "mdl/WorldNode.h"
#include "render/RenderBatch.h"
#include "render/RenderContext.h"
#include "render/RenderService.h"
#include "render/TextAnchor.h"

#include "kd/flat_set.h"
#include "kd/overload.h"
#include "kd/ranges/to.h"
#include "kd/string_compare.h"
#include "kd/string_format.h"

#include "vm/mat.h"
#include "vm/mat_ext.h"
#include "vm/scalar.h"
#include "vm/vec.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace tb::render
{
namespace
{

class EntityClassnameAnchor : public TextAnchor3D
{
private:
  const mdl::EntityNode& m_entityNode;

public:
  explicit EntityClassnameAnchor(const mdl::EntityNode& entityNode)
    : m_entityNode{entityNode}
  {
  }

private:
  vm::vec3f basePosition() const override
  {
    return vm::vec3f{
      m_entityNode.logicalBounds().center().xy(),
      m_entityNode.logicalBounds().max.z() + 2.0};
  }

  TextAlignment::Type alignment() const override { return TextAlignment::Bottom; }
};

// Helper values come from the entity's keys (case-insensitively, as in Source), then
// the definition's default.
std::optional<std::string> helperValue(const mdl::Entity& entity, const std::string& key)
{
  if (const auto* value = entity.property(key))
  {
    return *value;
  }
  for (const auto& property : entity.properties())
  {
    if (kdl::ci::str_is_equal(property.key(), key))
    {
      return property.value();
    }
  }
  if (const auto* definition = entity.definition())
  {
    for (const auto& propertyDefinition : definition->propertyDefinitions)
    {
      if (kdl::ci::str_is_equal(propertyDefinition.key, key))
      {
        return mdl::PropertyDefinition::defaultValue(propertyDefinition);
      }
    }
  }
  return std::nullopt;
}

// Leading numbers of a value such as "255 200 128 400" or "-90 0 0".
std::vector<float> helperNumbers(const mdl::Entity& entity, const std::string& key)
{
  auto result = std::vector<float>{};
  if (const auto value = helperValue(entity, key))
  {
    const auto* begin = value->data();
    const auto* end = begin + value->size();
    while (begin != end)
    {
      while (begin != end && std::isspace(static_cast<unsigned char>(*begin)))
      {
        ++begin;
      }
      auto number = 0.0f;
      const auto parsed = std::from_chars(begin, end, number);
      if (parsed.ec != std::errc{} || !std::isfinite(number))
      {
        break;
      }
      result.push_back(number);
      begin = parsed.ptr;
    }
  }
  return result;
}

std::optional<float> helperNumber(const mdl::Entity& entity, const std::string& key)
{
  const auto numbers = helperNumbers(entity, key);
  return numbers.empty() ? std::nullopt : std::optional{numbers.front()};
}

// Source light colour "r g b [brightness]", used only for its hue.
Color helperColor(const mdl::Entity& entity, const std::string& key, const Color& fallback)
{
  const auto numbers = helperNumbers(entity, key);
  if (numbers.size() < 3)
  {
    return fallback;
  }
  const auto clamp = [](const float v) { return std::clamp(v / 255.0f, 0.0f, 1.0f); };
  return RgbaF{clamp(numbers[0]), clamp(numbers[1]), clamp(numbers[2]), 1.0f};
}

// Source AngleVectors: positive pitch looks down.
struct Basis
{
  vm::vec3f forward;
  vm::vec3f right;
  vm::vec3f up;
};

Basis sourceBasis(const float pitch, const float yaw, const float roll)
{
  const auto p = vm::to_radians(pitch), y = vm::to_radians(yaw), r = vm::to_radians(roll);
  const auto sp = std::sin(p), cp = std::cos(p), sy = std::sin(y), cy = std::cos(y),
             sr = std::sin(r), cr = std::cos(r);
  return {
    vm::vec3f{cp * cy, cp * sy, -sp},
    vm::vec3f{-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp},
    vm::vec3f{cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp}};
}

// Hammer's pitchScale convention: the helper looks along pitch * -pitchScale, using
// the entity's "pitch" key when present (lights) and its angles otherwise.
Basis helperBasis(const mdl::Entity& entity, const float pitchScale)
{
  const auto angles = helperNumbers(entity, "angles");
  const auto pitchKey = helperNumber(entity, "pitch");
  const auto pitch = pitchKey ? *pitchKey : angles.size() > 0 ? angles[0] : 0.0f;
  return sourceBasis(
    -pitch * pitchScale, angles.size() > 1 ? angles[1] : 0.0f, angles.size() > 2 ? angles[2] : 0.0f);
}

std::vector<vm::vec3f> helperCircle(
  const vm::vec3f& center, const Basis& basis, const float radius, const size_t segments)
{
  auto points = std::vector<vm::vec3f>{};
  points.reserve(segments);
  for (size_t i = 0; i < segments; ++i)
  {
    const auto t = vm::Cf::two_pi() * float(i) / float(segments);
    points.push_back(center + radius * (std::cos(t) * basis.right + std::sin(t) * basis.up));
  }
  return points;
}

void renderLightCone(
  RenderService& renderService,
  const mdl::Entity& entity,
  const mdl::LightConeHelper& helper,
  const Color& fallbackColor)
{
  const auto basis = helperBasis(entity, helper.pitchScale);
  const auto apex = vm::vec3f{entity.origin()};
  auto length = 128.0f;
  for (const auto* key : {"_distance", "_fifty_percent_distance"})
  {
    if (const auto value = helperNumber(entity, key); value && *value > 0.0f)
    {
      length = std::min(*value, 4096.0f);
      break;
    }
  }
  const auto color = helperColor(entity, helper.colorKey, fallbackColor).to<RgbaF>().toVec();
  for (const auto& [key, alpha] :
       {std::pair{helper.innerKey, 1.0f}, std::pair{helper.outerKey, 0.5f}})
  {
    const auto value = helperNumber(entity, key);
    const auto angle = value ? *value * helper.angleScale : 0.0f; // Half angle.
    if (angle <= 0.0f || angle >= 89.0f)
    {
      continue;
    }
    renderService.setForegroundColor(RgbaF{color[0], color[1], color[2], alpha});
    const auto circle = helperCircle(
      apex + length * basis.forward, basis, length * std::tan(vm::to_radians(angle)), 32);
    renderService.renderPolygonOutline(circle);
    auto spokes = std::vector<vm::vec3f>{};
    for (size_t i = 0; i < circle.size(); i += circle.size() / 4)
    {
      spokes.push_back(apex);
      spokes.push_back(circle[i]);
    }
    renderService.renderLines(spokes);
  }
}

void renderFrustum(
  RenderService& renderService,
  const mdl::Entity& entity,
  const mdl::FrustumHelper& helper,
  const Color& fallbackColor)
{
  const auto fov = helperNumber(entity, helper.fovKey).value_or(90.0f);
  const auto nearDistance = std::max(helperNumber(entity, helper.nearKey).value_or(4.0f), 0.0f);
  const auto farDistance =
    std::min(helperNumber(entity, helper.farKey).value_or(750.0f), 16384.0f);
  if (fov <= 0.0f || fov >= 179.0f || farDistance <= nearDistance)
  {
    return;
  }
  const auto basis = helperBasis(entity, helper.pitchScale);
  const auto origin = vm::vec3f{entity.origin()};
  const auto halfWidth = std::tan(vm::to_radians(fov / 2.0f));
  const auto rectangle = [&](const float distance) {
    const auto center = origin + distance * basis.forward;
    const auto extent = distance * halfWidth;
    return std::vector<vm::vec3f>{
      center + extent * (basis.right + basis.up),
      center + extent * (basis.right - basis.up),
      center + extent * (-basis.right - basis.up),
      center + extent * (-basis.right + basis.up)};
  };
  const auto nearRectangle = rectangle(nearDistance);
  const auto farRectangle = rectangle(farDistance);
  renderService.setForegroundColor(helperColor(entity, helper.colorKey, fallbackColor));
  renderService.renderPolygonOutline(nearRectangle);
  renderService.renderPolygonOutline(farRectangle);
  auto edges = std::vector<vm::vec3f>{};
  for (size_t i = 0; i < 4; ++i)
  {
    edges.push_back(nearRectangle[i]);
    edges.push_back(farRectangle[i]);
  }
  renderService.renderLines(edges);
}

// Link anchors of every entity in the map whose key has one of the wanted values,
// which compare case-insensitively. Wanted values are grouped by key and hashed, so
// the map traversal costs one lookup per entity and key however many entities are
// selected; a query per selected entity made Select All quadratic.
class HelperTargets
{
  std::map<std::string, std::unordered_map<std::string, std::vector<vm::vec3f>>> m_byKey;

public:
  bool empty() const { return m_byKey.empty(); }

  void want(const std::string& key, const std::string& value)
  {
    m_byKey[key].try_emplace(kdl::str_to_lower(value));
  }

  const std::vector<vm::vec3f>* anchors(
    const std::string& key, const std::string& value) const
  {
    const auto values = m_byKey.find(key);
    if (values == m_byKey.end())
    {
      return nullptr;
    }
    const auto found = values->second.find(kdl::str_to_lower(value));
    return found != values->second.end() ? &found->second : nullptr;
  }

  void collect(const mdl::Node& node)
  {
    if (const auto* entityNode = dynamic_cast<const mdl::EntityNodeBase*>(&node))
    {
      for (auto& [key, values] : m_byKey)
      {
        if (const auto* value = entityNode->entity().property(key))
        {
          if (
            const auto found = values.find(kdl::str_to_lower(*value));
            found != values.end())
          {
            found->second.push_back(vm::vec3f{entityNode->linkTargetAnchor()});
          }
        }
      }
    }
    for (const auto* child : node.children())
    {
      collect(*child);
    }
  }
};

bool inSourceWorld(const mdl::EntityNode& node)
{
  const auto* root = static_cast<const mdl::Node*>(&node);
  while (root->parent())
  {
    root = root->parent();
  }
  const auto* world = dynamic_cast<const mdl::WorldNode*>(root);
  return world && world->mapFormat() == mdl::MapFormat::SourceVMF;
}

} // namespace

std::optional<SourceLightSprite> sourceLightSprite(
  const mdl::EntityNode& node, const vm::bbox3f& frameBounds)
{
  const auto& entity = node.entity();
  const auto& name = entity.classname();
  const auto sun = kdl::ci::str_is_equal(name, "light_environment");
  if (
    !sun && !kdl::ci::str_is_equal(name, "light")
    && !kdl::ci::str_is_equal(name, "light_spot"))
  {
    return std::nullopt;
  }
  if (!inSourceWorld(node))
  {
    return std::nullopt;
  }

  const auto white = RgbaF{1, 1, 1, 1};
  // Hammer places the sun above a separate helper model. We draw only the
  // billboard, so undo its vertical anchor in view space, not along world Z.
  return SourceLightSprite{
    helperColor(entity, "_light", white).to<RgbaF>(),
    sun ? helperColor(entity, "_ambient", white).to<RgbaF>() : RgbaF{0, 0, 0, 0},
    sun ? -frameBounds.center().z() : 0.0f};
}

EntityRenderer::EntityRenderer(
  Logger& logger,
  mdl::EntityModelManager& entityModelManager,
  const mdl::EditorContext& editorContext)
  : m_entityModelManager{entityModelManager}
  , m_editorContext{editorContext}
  , m_modelRenderer{logger, m_entityModelManager, m_editorContext}
{
}

void EntityRenderer::invalidate()
{
  invalidateBounds();
  reloadModels();
}

void EntityRenderer::clear()
{
  m_entities.clear();
  m_pointEntityWireframeBoundsRenderer = DirectEdgeRenderer();
  m_brushEntityWireframeBoundsRenderer = DirectEdgeRenderer();
  m_solidBoundsRenderer = TriangleRenderer();
  m_solidBounds2DRenderer = TriangleRenderer();
  m_modelRenderer.clear();
}

void EntityRenderer::reloadModels()
{
  m_modelRenderer.updateEntities(std::begin(m_entities), std::end(m_entities));
}

void EntityRenderer::addEntity(const mdl::EntityNode& entityNode)
{
  if (m_entities.insert(&entityNode).second)
  {
    m_modelRenderer.addEntity(entityNode);
    invalidateBounds();
  }
}

void EntityRenderer::removeEntity(const mdl::EntityNode& entityNode)
{
  if (auto it = m_entities.find(&entityNode); it != std::end(m_entities))
  {
    m_entities.erase(it);
    m_modelRenderer.removeEntity(entityNode);
    invalidateBounds();
  }
}

void EntityRenderer::invalidateEntity(const mdl::EntityNode& entityNode)
{
  m_modelRenderer.updateEntity(entityNode);
  invalidateBounds();
}

void EntityRenderer::invalidateEntityModels(
  const std::vector<const mdl::EntityModel*>& entityModels)
{
  const auto entityModelSet =
    std::unordered_set<const mdl::EntityModel*>{entityModels.begin(), entityModels.end()};
  for (const auto* entityNode : m_entities)
  {
    if (entityModelSet.contains(entityNode->entity().model()))
    {
      invalidateEntity(*entityNode);
    }
  }
}

void EntityRenderer::setShowOverlays(const bool showOverlays)
{
  m_showOverlays = showOverlays;
}

void EntityRenderer::setOverlayTextColor(const Color& overlayTextColor)
{
  m_overlayTextColor = overlayTextColor;
}

void EntityRenderer::setOverlayBackgroundColor(const Color& overlayBackgroundColor)
{
  m_overlayBackgroundColor = overlayBackgroundColor;
}

void EntityRenderer::setShowOccludedOverlays(const bool showOccludedOverlays)
{
  m_showOccludedOverlays = showOccludedOverlays;
}

void EntityRenderer::setTint(const bool tint)
{
  m_tint = tint;
}

void EntityRenderer::setTintColor(const Color& tintColor)
{
  m_tintColor = tintColor;
}

void EntityRenderer::setOverrideBoundsColor(const bool overrideBoundsColor)
{
  m_overrideBoundsColor = overrideBoundsColor;
}

void EntityRenderer::setBoundsColor(const Color& boundsColor)
{
  m_boundsColor = boundsColor;
}

void EntityRenderer::setShowOccludedBounds(const bool showOccludedBounds)
{
  m_showOccludedBounds = showOccludedBounds;
}

void EntityRenderer::setOccludedBoundsColor(const Color& occludedBoundsColor)
{
  m_occludedBoundsColor = occludedBoundsColor;
}

void EntityRenderer::setShowAngles(const bool showAngles)
{
  m_showAngles = showAngles;
}

void EntityRenderer::setAngleColor(const Color& angleColor)
{
  m_angleColor = angleColor;
}

bool EntityRenderer::visible(const mdl::EntityNode& entity) const
{
  return !entity.effectiveNativeVisibility().hidden()
         && (m_showHiddenEntities || m_editorContext.visible(entity));
}

void EntityRenderer::setShowHelpers(const bool showHelpers)
{
  m_showHelpers = showHelpers;
}

void EntityRenderer::setShowHiddenEntities(const bool showHiddenEntities)
{
  m_showHiddenEntities = showHiddenEntities;
}

void EntityRenderer::renderOpaque(RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (!m_entities.empty())
  {
    renderBounds(renderContext, renderBatch);
    renderModels(renderContext, renderBatch);
    renderClassnames(renderContext, renderBatch);
    renderAngles(renderContext, renderBatch);
    renderHelpers(renderContext, renderBatch);
  }
}

void EntityRenderer::renderTransparent(
  RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (!m_entities.empty())
  {
    renderTransparentModels(renderContext, renderBatch);
  }
}

void EntityRenderer::renderBounds(RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (!m_boundsValid)
  {
    validateBounds();
  }

  if (renderContext.showPointEntityBounds())
  {
    renderPointEntityWireframeBounds(renderBatch);
  }

  if (renderContext.showBrushEntityBounds())
  {
    renderBrushEntityWireframeBounds(renderBatch);
  }

  if (m_showHiddenEntities || renderContext.showPointEntities())
  {
    renderSolidBounds(renderContext, renderBatch);
  }
}

void EntityRenderer::renderPointEntityWireframeBounds(RenderBatch& renderBatch)
{
  if (m_showOccludedBounds)
  {
    m_pointEntityWireframeBoundsRenderer.renderOnTop(
      renderBatch, m_overrideBoundsColor, m_occludedBoundsColor);
  }

  m_pointEntityWireframeBoundsRenderer.render(
    renderBatch, m_overrideBoundsColor, m_boundsColor);
}

void EntityRenderer::renderBrushEntityWireframeBounds(RenderBatch& renderBatch)
{
  if (m_showOccludedBounds)
  {
    m_brushEntityWireframeBoundsRenderer.renderOnTop(
      renderBatch, m_overrideBoundsColor, m_occludedBoundsColor);
  }

  m_brushEntityWireframeBoundsRenderer.render(
    renderBatch, m_overrideBoundsColor, m_boundsColor);
}

void EntityRenderer::renderSolidBounds(
  RenderContext& renderContext, RenderBatch& renderBatch)
{
  m_solidBoundsRenderer.setApplyTinting(m_tint);
  m_solidBoundsRenderer.setTintColor(m_tintColor);
  renderBatch.add(&m_solidBoundsRenderer);

  if (!renderContext.render3D())
  {
    m_solidBounds2DRenderer.setApplyTinting(m_tint);
    m_solidBounds2DRenderer.setTintColor(m_tintColor);
    renderBatch.add(&m_solidBounds2DRenderer);
  }
}

void EntityRenderer::renderModels(RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (
    m_showHiddenEntities
    || (renderContext.showPointEntities() && renderContext.showPointEntityModels()))
  {
    m_modelRenderer.setApplyTinting(m_tint);
    m_modelRenderer.setTintColor(m_tintColor);
    m_modelRenderer.setShowHiddenEntities(m_showHiddenEntities);
    m_modelRenderer.renderOpaque(renderBatch);
  }
}

void EntityRenderer::renderTransparentModels(
  RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (
    m_showHiddenEntities
    || (renderContext.showPointEntities() && renderContext.showPointEntityModels()))
  {
    m_modelRenderer.setApplyTinting(m_tint);
    m_modelRenderer.setTintColor(m_tintColor);
    m_modelRenderer.setShowHiddenEntities(m_showHiddenEntities);
    m_modelRenderer.renderTransparent(renderBatch);
  }
}

void EntityRenderer::renderClassnames(
  RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (m_showOverlays && renderContext.showEntityClassnames())
  {
    auto renderService = render::RenderService{renderContext, renderBatch};
    renderService.setForegroundColor(m_overlayTextColor);
    renderService.setBackgroundColor(m_overlayBackgroundColor);

    for (const auto* entityNode : m_entities)
    {
      if (visible(*entityNode))
      {
        if (
          !entityNode->containingGroup()
          || entityNode->containingGroup() == m_editorContext.currentGroup())
        {
          if (m_showOccludedOverlays)
          {
            renderService.setShowOccludedObjects();
          }
          else
          {
            renderService.setHideOccludedObjects();
          }

          renderService.renderString(
            entityString(*entityNode), EntityClassnameAnchor{*entityNode});
        }
      }
    }
  }
}

void EntityRenderer::renderAngles(RenderContext& renderContext, RenderBatch& renderBatch)
{
  static constexpr auto maxDistance2 = 500.0f * 500.0f;

  if (m_showAngles)
  {
    const auto arrow = arrowHead(9.0f, 6.0f);

    auto renderService = RenderService{renderContext, renderBatch};
    renderService.setShowOccludedObjectsTransparent();
    renderService.setForegroundColor(m_angleColor);

    for (const auto* entityNode : m_entities)
    {
      if (!visible(*entityNode))
      {
        continue;
      }

      const auto rotation = vm::mat4x4f{entityNode->entity().rotation()};
      const auto direction = rotation * vm::vec3f{1, 0, 0};
      const auto center = vm::vec3f{entityNode->logicalBounds().center()};

      const auto toCam = renderContext.camera().position() - center;
      // only distance cull for perspective camera, since the 2D one is always very far
      // from the level
      if (
        renderContext.camera().perspectiveProjection()
        && vm::squared_length(toCam) > maxDistance2)
      {
        continue;
      }

      auto onPlane = toCam - vm::dot(toCam, direction) * direction;
      if (vm::is_zero(onPlane, vm::Cf::almost_zero()))
      {
        continue;
      }

      onPlane = vm::normalize(onPlane);

      const auto rotZ = rotation * vm::vec3f{0, 0, 1};
      const auto angle = -vm::measure_angle(rotZ, onPlane, direction);
      const auto matrix = vm::translation_matrix(center)
                          * vm::rotation_matrix(direction, angle) * rotation
                          * vm::translation_matrix(16.0f * vm::vec3f{0, 0, 1});


      const auto vertices =
        arrow | std::views::transform([&](const auto& x) { return matrix * x; })
        | kdl::ranges::to<std::vector>();
      renderService.renderPolygonOutline(vertices);
    }
  }
}

void EntityRenderer::renderHelpers(RenderContext& renderContext, RenderBatch& renderBatch)
{
  if (!m_showHelpers)
  {
    return;
  }

  const auto helpersOf = [](const mdl::EntityNode& entityNode) {
    const auto* definition = entityNode.entity().definition();
    return definition && definition->pointEntityDefinition
             ? &definition->pointEntityDefinition->helpers
             : nullptr;
  };

  // Resolve every line() endpoint with one traversal of the map.
  auto targets = HelperTargets{};
  const mdl::Node* root = nullptr;
  for (const auto* entityNode : m_entities)
  {
    const auto* helpers = visible(*entityNode) ? helpersOf(*entityNode) : nullptr;
    if (!helpers)
    {
      continue;
    }
    for (const auto& helper : *helpers)
    {
      if (const auto* line = std::get_if<mdl::LineHelper>(&helper))
      {
        const auto& entity = entityNode->entity();
        for (const auto& [otherKey, thisKey] :
             {std::pair{std::optional{line->otherKey}, std::optional{line->thisKey}},
              std::pair{line->endOtherKey, line->endThisKey}})
        {
          if (otherKey && thisKey)
          {
            if (const auto value = helperValue(entity, *thisKey); value && !value->empty())
            {
              targets.want(*otherKey, *value);
            }
          }
        }
        root = entityNode;
        while (root->parent())
        {
          root = root->parent();
        }
      }
    }
  }
  if (root && !targets.empty())
  {
    targets.collect(*root);
  }

  auto renderService = RenderService{renderContext, renderBatch};
  renderService.setShowOccludedObjectsTransparent();
  for (const auto* entityNode : m_entities)
  {
    const auto* helpers = visible(*entityNode) ? helpersOf(*entityNode) : nullptr;
    if (!helpers)
    {
      continue;
    }
    const auto& entity = entityNode->entity();
    const auto& color = boundsColor(*entityNode);
    const auto origin = vm::vec3f{entity.origin()};
    const auto anchorsFor = [&](const std::string& otherKey, const std::string& thisKey) {
      const auto value = helperValue(entity, thisKey);
      const auto* anchors = value ? targets.anchors(otherKey, *value) : nullptr;
      return anchors ? *anchors : std::vector<vm::vec3f>{};
    };
    for (const auto& helper : *helpers)
    {
      std::visit(
        kdl::overload(
          [&](const mdl::SphereHelper& sphere) {
            const auto radius = helperNumber(entity, sphere.radiusKey);
            if (radius && *radius > 0.0f && *radius < 65536.0f)
            {
              renderService.setForegroundColor(color);
              for (const auto axis : {vm::axis::x, vm::axis::y, vm::axis::z})
              {
                renderService.renderCircle(origin, axis, 48, *radius);
              }
            }
          },
          [&](const mdl::LineHelper& line) {
            const auto starts = line.endOtherKey && line.endThisKey
                                  ? anchorsFor(line.otherKey, line.thisKey)
                                  : std::vector<vm::vec3f>{vm::vec3f{
                                      entityNode->linkSourceAnchor()}};
            const auto ends = line.endOtherKey && line.endThisKey
                                ? anchorsFor(*line.endOtherKey, *line.endThisKey)
                                : anchorsFor(line.otherKey, line.thisKey);
            auto segments = std::vector<vm::vec3f>{};
            for (const auto& start : starts)
            {
              for (const auto& end : ends)
              {
                segments.push_back(start);
                segments.push_back(end);
              }
            }
            if (!segments.empty())
            {
              renderService.setForegroundColor(line.color);
              renderService.renderLines(segments);
            }
          },
          [&](const mdl::LightConeHelper& cone) {
            renderLightCone(renderService, entity, cone, color);
          },
          [&](const mdl::FrustumHelper& frustum) {
            renderFrustum(renderService, entity, frustum, color);
          }),
        helper);
    }
  }
}

std::vector<vm::vec3f> EntityRenderer::arrowHead(
  const float length, const float width) const
{
  // clockwise winding
  return std::vector{
    vm::vec3f{0.0f, width / 2.0f, 0.0f},
    vm::vec3f{length, 0.0f, 0.0f},
    vm::vec3f{0.0f, -width / 2.0f, 0.0f},
  };
}

void EntityRenderer::setHideModel(std::function<bool(const mdl::EntityNode&)> hideModel)
{
  m_modelRenderer.setHideModel(std::move(hideModel));
}

void EntityRenderer::invalidateBounds()
{
  m_boundsValid = false;
}

namespace
{

std::optional<RgbaF> sourceTriggerColor(const mdl::EntityNode& node)
{
  const auto& name = node.entity().classname();
  if (!kdl::ci::str_is_prefix(name, "trigger_") || !inSourceWorld(node))
  {
    return std::nullopt;
  }
  if (kdl::ci::str_is_equal(name, "trigger_teleport"))
  {
    return RgbaF{0.1f, 0.85f, 1.0f, 0.95f};
  }
  if (kdl::ci::str_is_equal(name, "trigger_hurt"))
  {
    return RgbaF{1.0f, 0.2f, 0.15f, 0.95f};
  }
  if (kdl::ci::str_is_equal(name, "trigger_push"))
  {
    return RgbaF{0.35f, 1.0f, 0.25f, 0.95f};
  }
  if (kdl::ci::str_is_equal(name, "trigger_multiple"))
  {
    return RgbaF{0.85f, 0.45f, 1.0f, 0.95f};
  }
  if (kdl::ci::str_is_equal(name, "trigger_once"))
  {
    return RgbaF{1.0f, 0.85f, 0.15f, 0.95f};
  }
  return RgbaF{1.0f, 0.55f, 0.15f, 0.95f};
}

void forEachTriggerEdge(
  const mdl::EntityNode& node, const mdl::EditorContext& context, const auto& addEdge)
{
  for (const auto* child : node.children())
  {
    const auto* brush = dynamic_cast<const mdl::BrushNode*>(child);
    if (brush && context.visible(*brush))
    {
      for (const auto* edge : brush->brush().edges())
      {
        addEdge(edge->firstVertex()->position(), edge->secondVertex()->position());
      }
    }
  }
}

auto makeWireFrameBoundsVertexBuilder(std::vector<gl::VertexTypes::P3::Vertex>& vertices)
{
  return [&](const vm::vec3d& v1, const vm::vec3d& v2) {
    vertices.emplace_back(vm::vec3f{v1});
    vertices.emplace_back(vm::vec3f{v2});
  };
}

auto makeColoredWireFrameBoundsVertexBuilder(
  std::vector<gl::VertexTypes::P3C4::Vertex>& vertices, const Color& color)
{
  return [&](const vm::vec3d& v1, const vm::vec3d& v2) {
    vertices.emplace_back(vm::vec3f{v1}, color.to<RgbaF>().toVec());
    vertices.emplace_back(vm::vec3f{v2}, color.to<RgbaF>().toVec());
  };
}

auto makeColoredSolidBoundsVertexBuilder(
  std::vector<gl::VertexTypes::P3NC4::Vertex>& vertices, const Color& color)
{
  return [&](
           const vm::vec3d& v1,
           const vm::vec3d& v2,
           const vm::vec3d& v3,
           const vm::vec3d& v4,
           const vm::vec3d& n) {
    vertices.emplace_back(vm::vec3f{v1}, vm::vec3f{n}, color.to<RgbaF>().toVec());
    vertices.emplace_back(vm::vec3f{v2}, vm::vec3f{n}, color.to<RgbaF>().toVec());
    vertices.emplace_back(vm::vec3f{v3}, vm::vec3f{n}, color.to<RgbaF>().toVec());
    vertices.emplace_back(vm::vec3f{v4}, vm::vec3f{n}, color.to<RgbaF>().toVec());
  };
}

// A little off the surface that the overlay lies on.
std::array<vm::vec3d, 4> overlayOutline(const mdl::SourceOverlay& overlay)
{
  auto result = overlay.positions();
  for (auto& position : result)
  {
    position = position + overlay.normal * 0.5;
  }
  return result;
}

template <typename AddEdge>
void forEachPointEntityEdge(const mdl::EntityNode& entityNode, const AddEdge& addEdge)
{
  if (const auto* overlay = entityNode.sourceOverlay())
  {
    const auto outline = overlayOutline(*overlay);
    for (size_t i = 0; i < outline.size(); ++i)
    {
      addEdge(outline[i], outline[(i + 1) % outline.size()]);
    }
  }
  else
  {
    entityNode.logicalBounds().for_each_edge(addEdge);
  }
}

template <typename AddFace>
void forEachPointEntityFace(const mdl::EntityNode& entityNode, const AddFace& addFace)
{
  if (const auto* overlay = entityNode.sourceOverlay())
  {
    const auto [a, b, c, d] = overlayOutline(*overlay);
    addFace(a, b, c, d, overlay->normal);
    addFace(d, c, b, a, -overlay->normal);
  }
  else
  {
    entityNode.logicalBounds().for_each_face(addFace);
  }
}

} // namespace

void EntityRenderer::appendBrushEntityBounds(
  const mdl::EntityNode& node, std::vector<gl::VertexTypes::P3C4::Vertex>& vertices) const
{
  // Use the cached brush-entity bounds pass, but trace each visible trigger solid
  // instead of boxing empty space between solids or above slopes.
  if (const auto color = sourceTriggerColor(node))
  {
    forEachTriggerEdge(
      node, m_editorContext, makeColoredWireFrameBoundsVertexBuilder(vertices, *color));
  }
  else
  {
    node.logicalBounds().for_each_edge(
      makeColoredWireFrameBoundsVertexBuilder(vertices, boundsColor(node)));
  }
}

void EntityRenderer::validateBounds()
{
  auto solidVertices = std::vector<gl::VertexTypes::P3NC4::Vertex>{};
  solidVertices.reserve(36 * m_entities.size());
  auto solidVertices2D = std::vector<gl::VertexTypes::P3NC4::Vertex>{};
  const auto solidVerticesFor = [&](const auto& entityNode) -> auto& {
    return m_modelRenderer.hidesModel(entityNode) ? solidVertices2D : solidVertices;
  };

  if (m_overrideBoundsColor)
  {
    using Vertex = gl::VertexTypes::P3::Vertex;
    auto pointEntityWireframeVertices = std::vector<Vertex>{};
    auto brushEntityWireframeVertices = std::vector<Vertex>{};

    pointEntityWireframeVertices.reserve(24 * m_entities.size());
    brushEntityWireframeVertices.reserve(24 * m_entities.size());

    for (const auto* entityNode : m_entities)
    {
      if (m_editorContext.visible(*entityNode))
      {
        const auto pointEntity = !entityNode->hasChildren();
        if (pointEntity)
        {
          forEachPointEntityEdge(
            *entityNode, makeWireFrameBoundsVertexBuilder(pointEntityWireframeVertices));

          const auto hasModel =
            entityNode->entity().model() && entityNode->entity().model()->data();
          if (!hasModel || entityNode->sourceOverlay())
          {
            forEachPointEntityFace(
              *entityNode,
              makeColoredSolidBoundsVertexBuilder(
                solidVerticesFor(*entityNode), m_boundsColor));
          }
        }
        else
        {
          const auto addEdge =
            makeWireFrameBoundsVertexBuilder(brushEntityWireframeVertices);
          if (sourceTriggerColor(*entityNode))
          {
            forEachTriggerEdge(*entityNode, m_editorContext, addEdge);
          }
          else
          {
            entityNode->logicalBounds().for_each_edge(addEdge);
          }
        }
      }
    }

    m_pointEntityWireframeBoundsRenderer = DirectEdgeRenderer{
      gl::VertexArray::move(std::move(pointEntityWireframeVertices)),
      gl::PrimType::Lines};
    m_brushEntityWireframeBoundsRenderer = DirectEdgeRenderer{
      gl::VertexArray::move(std::move(brushEntityWireframeVertices)),
      gl::PrimType::Lines};
  }
  else
  {
    using Vertex = gl::VertexTypes::P3C4::Vertex;
    auto pointEntityWireframeVertices = std::vector<Vertex>{};
    auto brushEntityWireframeVertices = std::vector<Vertex>{};

    pointEntityWireframeVertices.reserve(24 * m_entities.size());
    brushEntityWireframeVertices.reserve(24 * m_entities.size());

    for (auto* entityNode : m_entities)
    {
      if (m_editorContext.visible(*entityNode))
      {
        const auto isPointEntity = !entityNode->hasChildren();
        if (isPointEntity)
        {
          forEachPointEntityEdge(
            *entityNode,
            makeColoredWireFrameBoundsVertexBuilder(
              pointEntityWireframeVertices, boundsColor(*entityNode)));

          const auto hasModel =
            entityNode->entity().model() && entityNode->entity().model()->data();
          if (!hasModel || entityNode->sourceOverlay())
          {
            forEachPointEntityFace(
              *entityNode,
              makeColoredSolidBoundsVertexBuilder(
                solidVerticesFor(*entityNode), boundsColor(*entityNode)));
          }
        }
        else
        {
          appendBrushEntityBounds(*entityNode, brushEntityWireframeVertices);
        }
      }
    }

    m_pointEntityWireframeBoundsRenderer = DirectEdgeRenderer(
      gl::VertexArray::move(std::move(pointEntityWireframeVertices)),
      gl::PrimType::Lines);
    m_brushEntityWireframeBoundsRenderer = DirectEdgeRenderer(
      gl::VertexArray::move(std::move(brushEntityWireframeVertices)),
      gl::PrimType::Lines);
  }

  m_solidBoundsRenderer = TriangleRenderer{
    gl::VertexArray::move(std::move(solidVertices)), gl::PrimType::Quads};
  m_solidBounds2DRenderer = TriangleRenderer{
    gl::VertexArray::move(std::move(solidVertices2D)), gl::PrimType::Quads};
  m_boundsValid = true;
}

gl::AttrString EntityRenderer::entityString(const mdl::EntityNode& entityNode) const
{
  const auto& classname = entityNode.entity().classname();
  // const mdl::AttributeValue& targetname =
  // entity->attribute(mdl::AttributeNames::Targetname);

  auto str = gl::AttrString{};
  str.appendCentered(classname);
  // if (!targetname.empty())
  // str.appendCentered(targetname);
  return str;
}

const Color& EntityRenderer::boundsColor(const mdl::EntityNode& entityNode) const
{
  if (const auto* definition = entityNode.entity().definition())
  {
    return definition->color;
  }
  return m_boundsColor;
}

} // namespace tb::render
