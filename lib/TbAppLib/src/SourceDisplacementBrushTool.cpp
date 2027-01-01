/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceDisplacementBrushTool.h"

#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/Hit.h"
#include "mdl/HitAdapter.h"
#include "mdl/HitFilter.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_NativeVisgroups.h"
#include "mdl/PickResult.h"
#include "mdl/Selection.h"
#include "mdl/SourceDisplacement.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "render/RenderContext.h"
#include "render/RenderService.h"
#include "ui/GestureTracker.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"

#include "vm/vec.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace tb::ui
{
namespace
{
// Every selected face, when all of them are native displacements (Hammer paints the
// whole displacement selection at once). Empty otherwise.
std::vector<mdl::BrushFaceHandle> selectedFaces(mdl::Map& map)
{
  const auto& faces = map.selection().brushFaces;
  if (
    !map.vmfScene() || faces.empty() || !map.selection().nodes.empty()
    || !std::ranges::all_of(
      faces, [](const auto& face) { return face.face().sourceDisplacement() != nullptr; }))
  {
    return {};
  }
  return faces;
}
// While the selection is displacement faces, plain and Shift drags (and clicks) on one
// of them paint it. Ctrl+Alt(+Shift) works too.
bool explicitModifiers(const InputState& input)
{
  const auto keys = input.modifierKeys();
  const auto paint = ModifierKeys::CtrlCmd | ModifierKeys::Alt;
  return keys == paint || keys == (paint | ModifierKeys::Shift);
}
bool plainModifiers(const InputState& input)
{
  const auto keys = input.modifierKeys();
  return keys == ModifierKeys::None || keys == ModifierKeys::Shift;
}
struct Hit
{
  mdl::BrushFaceHandle face;
  vm::vec3d point;
};
std::optional<Hit> selectedHit(
  const InputState& input, const std::vector<mdl::BrushFaceHandle>& selected)
{
  const auto& hit =
    input.pickResult().first(mdl::HitFilters::type(mdl::BrushNode::BrushHitType));
  const auto face = mdl::hitToFaceHandle(hit);
  return face && std::ranges::find(selected, *face) != selected.end()
             && vm::is_finite(hit.hitPoint())
           ? std::optional{Hit{*face, hit.hitPoint()}}
           : std::nullopt;
}
std::optional<vm::vec3d> hitPoint(
  const InputState& input, const std::vector<mdl::BrushFaceHandle>& selected)
{
  const auto hit = selectedHit(input, selected);
  return hit ? std::optional{hit->point} : std::nullopt;
}
bool sculptsDistances(const SourceDisplacementBrushMode mode)
{
  return mode != SourceDisplacementBrushMode::Blend;
}
bool claimsGesture(MapDocument& document, const InputState& input)
{
  if (!input.mouseButtonsPressed(MouseButtons::Left))
  {
    return false;
  }
  const auto faces = selectedFaces(document.map());
  if (faces.empty())
  {
    return false;
  }
  // Plain drags only claim the selected displacement under the cursor, so ordinary
  // selection and camera gestures keep working everywhere else.
  return explicitModifiers(input) || (plainModifiers(input) && hitPoint(input, faces));
}
bool writable(
  mdl::Map& map,
  const std::vector<mdl::BrushFaceHandle>& faces,
  const SourceDisplacementBrushMode mode)
{
  return !faces.empty() && !map.isReadOnlyVmfPreview()
         && std::ranges::all_of(faces, [&](const auto& face) {
              const auto& mesh = *face.face().sourceDisplacement();
              const auto admitted = sculptsDistances(mode) ? mesh.canSculptDistances()
                                                           : mesh.canPaintAlphas();
              return admitted && map.editorContext().visible(face.node(), face.face())
                     && map.editorContext().editable(face.node(), face.face());
            });
}
using StrokeTargets =
  std::vector<std::pair<std::optional<mdl::NativeVisgroupMemberId>, size_t>>;
StrokeTargets strokeTargets(mdl::Map& map, const std::vector<mdl::BrushFaceHandle>& faces)
{
  auto targets = StrokeTargets{};
  for (const auto& face : faces)
  {
    targets.emplace_back(
      map.vmfScene()->registeredVisgroupMember(face.node()), face.face().lineNumber());
  }
  return targets;
}
class DisplacementStroke : public GestureTracker
{
  MapDocument& m_document;
  mdl::Map* m_map;
  uint64_t m_mapGeneration;
  SourceDisplacementBrushSettings m_settings;
  StrokeTargets m_targets;
  std::optional<uint64_t> m_transaction;
  std::optional<std::pair<float, float>> m_lastMouse;
  std::optional<vm::vec3d> m_lastPoint;
  bool m_running = false;
  bool m_painted = false;
  // Shared with the tool, which draws the footprint: whether this stroke lowers. The
  // direction is fixed when the stroke starts, whatever Shift does afterwards.
  std::shared_ptr<std::optional<bool>> m_direction;

  void stopRunning()
  {
    m_running = false;
    m_direction->reset();
  }

public:
  DisplacementStroke(
    MapDocument& document,
    const InputState& input,
    std::shared_ptr<std::optional<bool>> direction)
    : m_document{document}
    , m_map{&document.map()}
    , m_mapGeneration{document.mapGeneration()}
    , m_settings{document.displacementBrush()}
    , m_direction{std::move(direction)}
  {
    const auto mode = m_settings.mode;
    // m_settings.amount is what one dab applies at the centre, signed for the
    // direction of this stroke.
    if (mode == SourceDisplacementBrushMode::Blend)
    {
      m_settings.amount = m_settings.alphaAmount;
    }
    else if (mode == SourceDisplacementBrushMode::Smooth)
    {
      m_settings.amount = m_settings.smoothStrength;
    }
    const auto faces = selectedFaces(*m_map);
    const auto start = selectedHit(input, faces);
    if (
      !writable(*m_map, faces, mode) || m_map->commandProcessor().isTransactionActive()
      || !std::isfinite(m_settings.radius) || m_settings.radius <= 0
      || m_settings.radius > 1048576 || !std::isfinite(m_settings.amount)
      || m_settings.amount <= 0
      || m_settings.amount > (mode == SourceDisplacementBrushMode::Blend    ? 255
                              : mode == SourceDisplacementBrushMode::Smooth ? 1
                                                                            : 1048576)
      || !std::isfinite(m_settings.level) || std::abs(m_settings.level) > 1048576
      || !start)
    {
      return;
    }
    m_targets = strokeTargets(*m_map, faces);
    if (std::ranges::any_of(
          m_targets, [](const auto& target) { return !target.first.has_value(); }))
    {
      return;
    }
    const auto shift = (input.modifierKeys() & ModifierKeys::Shift) != 0;
    if (mode == SourceDisplacementBrushMode::Level && shift)
    {
      // Level to the height where the stroke starts.
      m_settings.level =
        start->face.face().sourceDisplacement()->distanceNearest(start->point);
    }
    const auto lowers = (mode == SourceDisplacementBrushMode::Lower) != shift
                        && mode != SourceDisplacementBrushMode::Level
                        && mode != SourceDisplacementBrushMode::Smooth;
    if (lowers)
    {
      m_settings.amount = -m_settings.amount;
    }
    m_map->startTransaction(
      mode == SourceDisplacementBrushMode::Blend    ? "Paint Displacement Blend"
      : mode == SourceDisplacementBrushMode::Level  ? "Level Displacement"
      : mode == SourceDisplacementBrushMode::Smooth ? "Smooth Displacement"
      : lowers                                      ? "Lower Displacement"
                                                    : "Raise Displacement",
      mdl::TransactionScope::LongRunning);
    m_transaction = m_map->commandProcessor().outerTransactionId();
    m_running = true;
    *m_direction = lowers;
    update(input);
  }
  ~DisplacementStroke() override { cancel(); }
  // The faces this stroke started on, while they are still exactly the selection.
  std::vector<mdl::BrushFaceHandle> currentFaces()
  {
    if (
      !m_running || m_document.mapGeneration() != m_mapGeneration
      || &m_document.map() != m_map)
    {
      return {};
    }
    if (
      m_map->commandProcessor().outerTransactionId() != m_transaction
      || m_map->commandProcessor().transactionDepth() != 1)
    {
      return {};
    }
    const auto faces = selectedFaces(*m_map);
    if (!writable(*m_map, faces, m_settings.mode) || strokeTargets(*m_map, faces) != m_targets)
    {
      return {};
    }
    return faces;
  }
  bool update(const InputState& input) override
  {
    // Modifier keys pressed or released during the drag do not end it: what the
    // stroke does was fixed when it started, like every other drag in the editor.
    const auto faces = currentFaces();
    if (faces.empty())
    {
      cancel();
      return false;
    }
    const auto mouse = std::pair{input.mouseX(), input.mouseY()};
    if (m_lastMouse == mouse)
    {
      return true; // Synthetic repicks after our own geometry edit are not more paint.
    }
    const auto point = hitPoint(input, faces);
    if (!point)
    {
      return true; // Over void/other faces: keep the stroke, never expand its targets.
    }
    if (m_lastPoint && vm::length(*point - *m_lastPoint) < m_settings.radius / 8.0)
    {
      return true;
    }
    m_lastMouse = mouse;
    m_lastPoint = point;
    const auto radius = m_settings.radius;
    const auto amount = m_settings.amount;
    const auto success = [&] {
      switch (m_settings.mode)
      {
      case SourceDisplacementBrushMode::Raise:
      case SourceDisplacementBrushMode::Lower:
        return mdl::paintSourceDisplacementDistances(*m_map, *point, radius, amount);
      case SourceDisplacementBrushMode::Level:
        return mdl::levelSourceDisplacementDistances(
          *m_map, *point, radius, m_settings.level, amount);
      case SourceDisplacementBrushMode::Smooth:
        return mdl::smoothSourceDisplacementDistances(*m_map, *point, radius, amount);
      case SourceDisplacementBrushMode::Blend:
        return mdl::paintSourceDisplacementAlphas(*m_map, *point, radius, amount);
      }
      return false;
    }();
    if (!success && !m_painted)
    {
      cancel();
      return false;
    }
    // A later dab that the model refuses (a sample would leave the world bounds, say)
    // changes nothing and is skipped. What the stroke already painted stays.
    m_painted = m_painted || success;
    return true;
  }
  void end(const InputState&) override
  {
    if (!currentFaces().empty())
    {
      stopRunning();
      m_map->commitTransaction();
    }
    else
    {
      cancel();
    }
  }
  void cancel() override
  {
    const auto wasRunning = m_running;
    stopRunning();
    if (
      wasRunning && m_document.mapGeneration() == m_mapGeneration
      && &m_document.map() == m_map
      && m_map->commandProcessor().outerTransactionId() == m_transaction
      && m_map->commandProcessor().transactionDepth() == 1)
    {
      m_map->cancelTransaction();
    }
  }
};
} // namespace

SourceDisplacementBrushTool::SourceDisplacementBrushTool(MapDocument& document)
  : ToolController{}
  , Tool{true}
  , m_document{document}
{
}
Tool& SourceDisplacementBrushTool::tool()
{
  return *this;
}
const Tool& SourceDisplacementBrushTool::tool() const
{
  return *this;
}
bool SourceDisplacementBrushTool::cancel()
{
  return false;
}
bool SourceDisplacementBrushTool::mouseClick(const InputState& input)
{
  if (!claimsGesture(m_document, input))
  {
    return false;
  }
  auto dab = DisplacementStroke{m_document, input, m_strokeLowers};
  dab.end(input);
  return true; // Refusal/no-op must not fall through to the material-copy gesture.
}
bool SourceDisplacementBrushTool::mouseDoubleClick(const InputState& input)
{
  // The second of two quick dabs arrives as a double click and nothing else. Left to
  // the selection tool it would replace the face selection that is being painted.
  return mouseClick(input);
}
std::unique_ptr<GestureTracker> SourceDisplacementBrushTool::doAcceptMouseDrag(
  const InputState& input)
{
  return claimsGesture(m_document, input)
           ? std::make_unique<DisplacementStroke>(m_document, input, m_strokeLowers)
           : nullptr;
}
void SourceDisplacementBrushTool::render(
  const InputState& input,
  render::RenderContext& renderContext,
  render::RenderBatch& renderBatch)
{
  const auto& settings = m_document.displacementBrush();
  if (!renderContext.render3D())
  {
    return;
  }
  const auto faces = selectedFaces(m_document.map());
  const auto point = faces.empty() ? std::nullopt : hitPoint(input, faces);
  if (!point || !std::isfinite(settings.radius) || settings.radius <= 0)
  {
    return;
  }
  const auto& hit =
    input.pickResult().first(mdl::HitFilters::type(mdl::BrushNode::BrushHitType));
  const auto face = mdl::hitToFaceHandle(hit);
  if (!face)
  {
    return;
  }

  // The brush footprint: a circle of the world radius in the face plane, lifted off the
  // surface, coloured by what a stroke would do now.
  const auto normal = vm::vec3f{face->face().boundary().normal};
  const auto reference =
    std::abs(normal.z()) < 0.9f ? vm::vec3f{0, 0, 1} : vm::vec3f{1, 0, 0};
  const auto u = vm::normalize(vm::cross(normal, reference));
  const auto v = vm::cross(normal, u);
  const auto center = vm::vec3f{*point} + 0.5f * normal;
  const auto radius = static_cast<float>(settings.radius);
  auto circle = std::vector<vm::vec3f>{};
  constexpr auto Segments = size_t{48};
  for (size_t i = 0; i < Segments; ++i)
  {
    const auto t = 2.0f * vm::Cf::pi() * float(i) / float(Segments);
    circle.push_back(center + radius * (std::cos(t) * u + std::sin(t) * v));
  }
  // While a stroke runs, show what it does, not what Shift would start now.
  const auto shift = (input.modifierKeys() & ModifierKeys::Shift) != 0;
  const auto lower = m_strokeLowers->value_or(
    (settings.mode == SourceDisplacementBrushMode::Lower) != shift);
  const auto color = [&]() -> RgbaF {
    switch (settings.mode)
    {
    case SourceDisplacementBrushMode::Raise:
    case SourceDisplacementBrushMode::Lower:
      return lower ? RgbaF{1.0f, 0.35f, 0.3f, 1.0f} : RgbaF{0.35f, 1.0f, 0.4f, 1.0f};
    case SourceDisplacementBrushMode::Level:
      return RgbaF{0.95f, 0.95f, 0.95f, 1.0f};
    case SourceDisplacementBrushMode::Smooth:
      return RgbaF{0.35f, 0.85f, 1.0f, 1.0f};
    case SourceDisplacementBrushMode::Blend:
      return lower ? RgbaF{1.0f, 0.6f, 0.2f, 1.0f} : RgbaF{1.0f, 0.9f, 0.3f, 1.0f};
    }
    return RgbaF{1.0f, 1.0f, 1.0f, 1.0f};
  }();

  auto renderService = render::RenderService{renderContext, renderBatch};
  renderService.setShowOccludedObjectsTransparent();
  renderService.setLineWidth(2.0f);
  renderService.setForegroundColor(color);
  renderService.renderPolygonOutline(circle);
  const auto tick = std::min(radius * 0.15f, 8.0f);
  renderService.renderLines({center - tick * u, center + tick * u, center - tick * v, center + tick * v});
  // Which way a raise or lower stroke moves the surface.
  if (
    settings.mode == SourceDisplacementBrushMode::Raise
    || settings.mode == SourceDisplacementBrushMode::Lower)
  {
    renderService.renderLine(center, center + (lower ? -1.0f : 1.0f) * tick * 2.0f * normal);
  }
}
} // namespace tb::ui
