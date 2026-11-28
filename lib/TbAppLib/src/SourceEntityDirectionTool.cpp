/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceEntityDirectionTool.h"

#include "gl/Camera.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/EntityDefinition.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/Grid.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/NodeContents.h"
#include "mdl/Selection.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "render/RenderContext.h"
#include "render/RenderService.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"
#include "ui/ToolController.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace tb::ui
{
namespace
{
std::optional<SourceEntityDirectionTarget> directionTarget(MapDocument& document)
{
  auto& map = document.map();
  const auto& key = document.entityDirectionProperty();
  if (
    key.empty() || !map.vmfScene() || map.isReadOnlyVmfPreview()
    || !map.isCurrentDocumentStateObservable() || map.selection().hasBrushFaces()
    || map.selection().allEntities().size() != 1)
  {
    return std::nullopt;
  }
  auto* node = dynamic_cast<mdl::EntityNode*>(map.selection().allEntities().front());
  if (
    !node || !map.editorContext().visible(*node) || !map.editorContext().editable(*node))
  {
    return std::nullopt;
  }
  const auto* stored = node->entity().property(key);
  const auto* definition = node->entity().definition();
  const auto* propertyDefinition =
    definition ? mdl::getKeyValuePropertyDefinition(*definition, key) : nullptr;
  if (propertyDefinition && propertyDefinition->readOnly)
  {
    return std::nullopt;
  }
  // Match the inspector's declared default, not a guessed zero. Selection only
  // borrows it; native insertion is deferred until an actual changed edit.
  const auto value = stored ? std::optional<std::string>{*stored}
                     : propertyDefinition
                       ? mdl::PropertyDefinition::defaultValue(*propertyDefinition)
                       : std::nullopt;
  if (!value)
  {
    return std::nullopt;
  }
  // Source fields are case-insensitive on disk; never edit an ambiguous alias.
  for (const auto& property : node->entity().properties())
  {
    if (
      property.key() != key && property.key().size() == key.size()
      && std::equal(
        property.key().begin(),
        property.key().end(),
        key.begin(),
        [](unsigned char a, char b) {
          return (a >= 'A' && a <= 'Z' ? a + ('a' - 'A') : a) == b;
        }))
    {
      return std::nullopt;
    }
  }
  auto direction = mdl::parseSourceEntityDirection(key, *value);
  if (!direction)
  {
    return std::nullopt;
  }
  // A point model's asymmetric bounds can change with its angles; its origin
  // remains the stable aiming pivot. Brush bounds don't rotate for this tool.
  const auto center =
    node->children().empty() ? node->entity().origin() : node->logicalBounds().center();
  if (
    !std::isfinite(center.x()) || !std::isfinite(center.y())
    || !std::isfinite(center.z()))
  {
    return std::nullopt;
  }
  auto id = map.vmfScene()->nativeId(*node);
  if (id.empty())
  {
    return std::nullopt;
  }
  return SourceEntityDirectionTarget{
    node, std::move(id), key, *value, stored != nullptr, *direction, center};
}

bool nativePropertyEditable(mdl::Map& map, const SourceEntityDirectionTarget& target)
{
  try
  {
    auto probe = target.node->entity();
    // A real changed value exercises native scalar admission without writing anything.
    const auto first = target.key == "angle" ? "123.456789" : "12.345 67.89 23.456";
    const auto alternate = target.key == "angle" ? "234.56789" : "23.456 78.9 34.567";
    probe.addOrUpdateProperty(target.key, target.value == first ? alternate : first);
    map.vmfScene()->validateContents(
      *target.node, mdl::NodeContents{std::move(probe)}, map.worldBounds());
    return true;
  }
  catch (const std::exception&)
  {
    return false;
  }
}
} // namespace

// Owns only its exact outer transaction, never a foreign root or nested child scope.
class SourceDirectionDragState
  : public std::enable_shared_from_this<SourceDirectionDragState>
{
  MapDocument& m_document;
  mdl::Map* m_map;
  uint64_t m_generation;
  SourceEntityDirectionTarget m_target;
  std::string m_lastValue;
  bool m_lastPresent;
  std::optional<uint64_t> m_transaction;
  bool m_running = false;
  bool m_writing = false;
  bool m_cancelPending = false;
  NotifierConnection m_connection;
  std::shared_ptr<SourceDirectionDragState> m_deferredCleanup;

  bool sameMap() const
  {
    return m_document.mapGeneration() == m_generation && &m_document.map() == m_map;
  }
  bool ownsScope() const
  {
    return m_running && sameMap()
           && m_map->commandProcessor().outerTransactionId() == m_transaction
           && m_map->commandProcessor().transactionDepth() == 1;
  }
  bool bound() const
  {
    if (!sameMap())
    {
      return false;
    }
    const auto target = directionTarget(m_document);
    return target && target->node == m_target.node
           && target->nativeId == m_target.nativeId && target->key == m_target.key
           && target->value == m_lastValue && target->propertyPresent == m_lastPresent;
  }

public:
  SourceDirectionDragState(MapDocument& document, SourceEntityDirectionTarget target)
    : m_document{document}
    , m_map{&document.map()}
    , m_generation{document.mapGeneration()}
    , m_target{std::move(target)}
    , m_lastValue{m_target.value}
    , m_lastPresent{m_target.propertyPresent}
  {
  }
  ~SourceDirectionDragState() { cancel(); }
  void begin()
  {
    m_map->startTransaction("Set Entity Direction", mdl::TransactionScope::LongRunning);
    m_transaction = m_map->commandProcessor().outerTransactionId();
    m_running = true;
    const auto weak = weak_from_this();
    const auto cancel = [weak](auto&&...) {
      if (const auto state = weak.lock())
      {
        state->cancel();
      }
    };
    m_connection += m_document.documentWillChangeMapNotifier.connect([weak] {
      if (const auto state = weak.lock())
      {
        state->invalidate();
      }
    });
    m_connection += m_document.selectionDidChangeNotifier.connect(cancel);
    m_connection += m_document.editorContextDidChangeNotifier.connect(cancel);
    m_connection += m_document.nodeVisibilityDidChangeNotifier.connect(cancel);
    m_connection += m_document.nodeLockingDidChangeNotifier.connect(cancel);
    m_connection += m_document.entityDirectionPropertyDidChangeNotifier.connect([weak] {
      if (
        const auto state = weak.lock();
        state && state->m_document.entityDirectionProperty() != state->m_target.key)
      {
        state->cancel();
      }
    });
    m_connection += m_map->transactionScopeDidCloseNotifier.connect([weak] {
      if (const auto state = weak.lock(); state && state->m_running)
      {
        if (state->m_cancelPending)
        {
          state->cancel();
        }
        else if (
          !state->sameMap()
          || state->m_map->commandProcessor().outerTransactionId()
               != state->m_transaction)
        {
          state->m_running = false;
          state->m_deferredCleanup.reset();
        }
        else if (state->ownsScope() && !state->m_writing && !state->bound())
        {
          state->cancel();
        }
      }
    });
  }
  bool setValue(const std::string& value)
  {
    if (
      m_cancelPending || !ownsScope() || !bound()
      || !mdl::parseSourceEntityDirection(m_target.key, value))
    {
      cancel();
      return false;
    }
    if (value == m_lastValue)
    {
      return true;
    }
    m_writing = true;
    auto success = false;
    try
    {
      success = mdl::setEntityProperty(*m_map, m_target.key, value);
    }
    catch (const std::exception&)
    {
      success = false;
    }
    m_writing = false;
    if (!success || !m_running || m_cancelPending)
    {
      cancel();
      return false;
    }
    m_lastValue = value;
    m_lastPresent = true;
    return true;
  }
  void rotate(const vm::vec3d& axis, const double angle)
  {
    const auto value =
      mdl::rotateSourceEntityDirection(m_target.key, m_target.value, axis, angle);
    if (!value || !setValue(*value))
    {
      cancel();
    }
  }
  void end()
  {
    if (!m_cancelPending && ownsScope() && bound() && m_lastValue != m_target.value)
    {
      m_running = false;
      const auto collation = m_map->isCommandCollationEnabled();
      m_map->setIsCommandCollationEnabled(false);
      m_map->commitTransaction();
      m_map->setIsCommandCollationEnabled(collation);
    }
    else
    {
      cancel(); // A zero/full-turn drag preserves bytes and creates no undo entry.
    }
  }
  void cancel()
  {
    if (!m_running)
    {
      return;
    }
    if (
      sameMap() && m_map->commandProcessor().outerTransactionId() == m_transaction
      && m_map->commandProcessor().transactionDepth() > 1)
    {
      m_cancelPending = true;
      m_deferredCleanup = shared_from_this();
      return;
    }
    const auto owned = ownsScope();
    m_running = false;
    m_cancelPending = false;
    const auto keepAlive = std::exchange(m_deferredCleanup, {});
    if (owned)
    {
      m_map->cancelTransaction();
    }
  }
  void invalidate()
  {
    // A foreign child must not be closed, but the retiring map/document will
    // never supply a future cleanup boundary. Drop that self-retention now.
    cancel();
    m_running = false;
    m_cancelPending = false;
    m_map = nullptr;
    m_connection.disconnect();
    m_deferredCleanup.reset();
  }
};

namespace
{
class DirectionRingDrag : public RingDragTracker
{
  std::shared_ptr<SourceDirectionDragState> m_state;

public:
  explicit DirectionRingDrag(std::shared_ptr<SourceDirectionDragState> state)
    : m_state{std::move(state)}
  {
  }
  ~DirectionRingDrag() override { cancel(); }
  void apply(const vm::vec3d&, const vm::vec3d& axis, double angle) override
  {
    if (m_state)
    {
      m_state->rotate(axis, angle);
    }
  }
  void end() override
  {
    if (m_state)
    {
      m_state->end();
    }
  }
  void cancel() override
  {
    if (m_state)
    {
      m_state->cancel();
    }
  }
};
class DirectionController : public ToolControllerGroup
{
  SourceEntityDirectionTool& m_tool;

public:
  explicit DirectionController(SourceEntityDirectionTool& tool)
    : m_tool{tool}
  {
    addController(createRingHandlePart3D(tool));
  }
  Tool& tool() override { return m_tool; }
  const Tool& tool() const override { return m_tool; }
  bool doShouldHandleMouseDrag(const InputState&) const override
  {
    return m_tool.canEdit();
  }
  void pick(const InputState& input, mdl::PickResult& result) override
  {
    m_tool.updateHandle();
    if (m_tool.target())
    {
      result.addHit(m_tool.handle().pick3D(input.pickRay(), input.camera()));
    }
  }
  void render(
    const InputState& input,
    render::RenderContext& context,
    render::RenderBatch& batch) override
  {
    m_tool.updateHandle();
    if (!m_tool.target())
    {
      return;
    }
    m_tool.renderArrow(context, batch);
    m_tool.handle().renderHandle3D(context, batch);
    ToolControllerGroup::render(input, context, batch);
  }
};
} // namespace

SourceEntityDirectionTool::SourceEntityDirectionTool(MapDocument& document)
  : Tool{false}
  , m_document{document}
{
  m_handle.setCenterHandleVisible(false);
  m_connection +=
    document.documentWillChangeMapNotifier.connect([this] { cancelDrag(); });
  m_connection += document.entityDirectionPropertyDidChangeNotifier.connect([this] {
    if (const auto state = m_drag.lock(); state)
    {
      cancelDrag();
    }
    updateHandle();
  });
}
SourceEntityDirectionTool::~SourceEntityDirectionTool()
{
  cancelDrag();
}
std::optional<SourceEntityDirectionTarget> SourceEntityDirectionTool::target() const
{
  return directionTarget(m_document);
}
bool SourceEntityDirectionTool::canEdit() const
{
  if (m_document.map().commandProcessor().isTransactionActive())
  {
    return false;
  }
  const auto current = target();
  return current && nativePropertyEditable(m_document.map(), *current);
}
bool SourceEntityDirectionTool::doActivate()
{
  if (!canEdit())
  {
    return false;
  }
  updateHandle();
  return true;
}
bool SourceEntityDirectionTool::doDeactivate()
{
  cancelDrag();
  return true;
}
void SourceEntityDirectionTool::cancelDrag()
{
  if (const auto state = m_drag.lock())
  {
    state->cancel();
  }
}
Tool& SourceEntityDirectionTool::tool()
{
  return *this;
}
const Tool& SourceEntityDirectionTool::tool() const
{
  return *this;
}
const RotateHandle& SourceEntityDirectionTool::handle() const
{
  return m_handle;
}
RotateHandle& SourceEntityDirectionTool::handle()
{
  return m_handle;
}
const mdl::Grid& SourceEntityDirectionTool::grid() const
{
  return m_document.map().grid();
}
double SourceEntityDirectionTool::handleSnapAngle() const
{
  return grid().angle();
}
vm::vec3d SourceEntityDirectionTool::handleCenter() const
{
  return m_handle.position();
}
void SourceEntityDirectionTool::setHandleCenter(const vm::vec3d&) {
} // Never move the entity or its handle center.
void SourceEntityDirectionTool::updateHandle()
{
  const auto current = target();
  if (!current)
  {
    m_handle.setAxes(false, false, false);
    return;
  }
  m_handle.setPosition(current->center);
  const auto yaw = current->direction.kind == mdl::SourceDirectionKind::Yaw;
  m_handle.setAxes(!yaw, !yaw, !yaw || !current->direction.vertical);
}
std::unique_ptr<RingDragTracker> SourceEntityDirectionTool::beginRingDrag()
{
  auto state = std::shared_ptr<SourceDirectionDragState>{};
  if (active() && canEdit())
  {
    state = std::make_shared<SourceDirectionDragState>(m_document, *target());
    state->begin();
    m_drag = state;
  }
  return std::make_unique<DirectionRingDrag>(std::move(state));
}
bool SourceEntityDirectionTool::setValue(const std::string& value)
{
  if (
    !active() || !canEdit()
    || !mdl::parseSourceEntityDirection(m_document.entityDirectionProperty(), value))
  {
    return false;
  }
  auto state = std::make_shared<SourceDirectionDragState>(m_document, *target());
  state->begin();
  m_drag = state;
  const auto result = state->setValue(value);
  if (result)
  {
    state->end();
  }
  else
  {
    state->cancel();
  }
  updateHandle();
  return result;
}
void SourceEntityDirectionTool::renderArrow(
  render::RenderContext& context, render::RenderBatch& batch) const
{
  const auto current = target();
  if (!current)
  {
    return;
  }
  const auto scale =
    double(context.camera().perspectiveScalingFactor(vm::vec3f{current->center}));
  if (!std::isfinite(scale) || scale <= 0)
  {
    return;
  }
  const auto forward = mdl::sourceEntityDirectionForward(current->direction);
  const auto reference =
    std::abs(forward.z()) < 0.9 ? vm::vec3d{0, 0, 1} : vm::vec3d{0, 1, 0};
  const auto side = vm::normalize(vm::cross(forward, reference)) * (6 * scale);
  const auto up = vm::cross(forward, side);
  const auto end = current->center + forward * (80 * scale);
  const auto back = end - forward * (12 * scale);
  auto service = render::RenderService{context, batch};
  service.setShowOccludedObjects();
  service.setForegroundColor(RgbaF{0.15f, 1.0f, 0.85f, 1.0f});
  service.setLineWidth(2.0f);
  service.renderLine(vm::vec3f{current->center}, vm::vec3f{end});
  for (const auto tip : {back + side, back - side, back + up, back - up})
  {
    service.renderLine(vm::vec3f{end}, vm::vec3f{tip});
  }
  service.renderString(current->key, vm::vec3f{end});
}
std::unique_ptr<ToolController> createSourceEntityDirectionToolController(
  SourceEntityDirectionTool& tool)
{
  return std::make_unique<DirectionController>(tool);
}
} // namespace tb::ui
